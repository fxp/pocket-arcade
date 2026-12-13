defmodule UsbDev.Catalog do
  @moduledoc "Downloads the public game catalog and installs verified GB, FC, SFC and MD releases."
  use GenServer
  alias UsbDev.Library

  @ipc "/tmp/pocket-arcade-store"
  @library "/data/pocket-arcade"
  @origin Application.compile_env(:usb_dev, :store_origin, "https://pocket-arcade-rg.chopinfeng.chatgpt.site")
  @max_rom 8 * 1024 * 1024

  def start_link(_), do: GenServer.start_link(__MODULE__, [], name: __MODULE__)

  def cache(bytes), do: GenServer.call(__MODULE__,{:cache,bytes},60_000)

  @impl true
  def handle_call({:cache,bytes},_from,games) do
    with {:ok,rows}<-parse(bytes), :ok<-atomic_write(Path.join(@library,"catalog.json"),bytes) do
      display(rows)
      {:reply,:ok,rows}
    else
      _->{:reply,:invalid,games}
    end
  end

  @impl true
  def init(_) do
    File.mkdir_p!(@ipc)
    File.mkdir_p!(@library)
    cached =
      with {:ok, bytes} <- File.read(Path.join(@library, "catalog.json")),
           {:ok, games} <- parse(bytes), do: games, else: (_ -> [])
    display(cached)
    status("START: refresh catalog")
    Process.send_after(self(), :poll, 200)
    {:ok, cached}
  end

  @impl true
  def handle_info(:poll, games) do
    request = Path.join(@ipc, "request")
    next =
      case File.read(request) do
        {:ok, text} ->
          File.rm!(request)
          command(String.trim(text), games)
        _ -> games
      end
    Process.send_after(self(), :poll, 350)
    {:noreply, next}
  end

  defp command("refresh", games) do
    status("Fetching catalog...")
    with {:ok, bytes} <- fetch("/api/catalog?v=4", 512 * 1024),
         {:ok, updated} <- parse(bytes),
         :ok <- atomic_write(Path.join(@library, "catalog.json"), bytes) do
      display(updated)
      status("A: download   START: refresh")
      updated
    else
      _ -> status("Offline or catalog unavailable. START: retry"); games
    end
  end

  defp command("install " <> id, games) do
    token = :crypto.strong_rand_bytes(16) |> Base.encode16(case: :lower)
    temp = Path.join([@library, "incoming", token <> ".part"])
    status("Downloading...")
    try do
      with %{} = game <- Enum.find(games, &(&1["id"] == id)),
           {:ok, rom} <- fetch(game["download"], game["size"]),
           true <- byte_size(rom) == game["size"],
           :ok <- File.write(temp, rom, [:exclusive, :sync]),
           "ok " <> _ <- Library.install(token, game["filename"], game["sha256"]) do
        status("Installed. B: game library")
      else
        _ -> status("Install failed. Check network or storage.")
      end
    after
      File.rm(temp)
    end
    games
  end

  defp command("scores " <> id, games) do
    if Enum.any?(games,&(&1["id"]==id)), do: UsbDev.Scores.refresh_board(id)
    games
  end
  defp command(_, games), do: games

  def parse(bytes) do
    with %{"version" => v, "games" => games} when v in [1,2,3,4] and is_list(games) <- :json.decode(bytes),
         true <- Enum.all?(games, &valid_game?/1),
         true <- length(Enum.uniq_by(games, & &1["id"])) == length(games),
         true <- length(Enum.uniq_by(games, &String.downcase(&1["filename"]))) == length(games) do
      {:ok, Enum.sort_by(games, &{-&1["downloads"], &1["id"]})}
    else
      _ -> {:error, :invalid_catalog}
    end
  rescue
    _ -> {:error, :invalid_catalog}
  end

  defp valid_game?(%{"id" => id, "filename" => name, "system" => platform, "englishTitle" => label,
        "download" => download, "sha256" => hash, "size" => size, "downloads" => count})
       when is_integer(size) and size in 16..33554432 and is_integer(count) and count >= 0 do
    (size<=@max_rom or platform=="GBA") and
    ((platform=="PCE" and size>=8192 and rem(size,8192)==0 and String.ends_with?(String.downcase(name),".pce")) or
      (platform=="GBA" and size>=192 and String.ends_with?(String.downcase(name),".gba")) or
      (platform=="SFC" and size>=32768 and String.ends_with?(String.downcase(name),".sfc")) or
      (platform=="MD" and size>=512 and String.ends_with?(String.downcase(name),".md")) or
      (platform=="GB" and size>=32768 and String.ends_with?(String.downcase(name),".gb")) or
      (platform=="FC" and String.ends_with?(String.downcase(name),".nes"))) and
    Regex.match?(~r/\A[a-z0-9][a-z0-9-]{0,63}\z/, id) and
      Regex.match?(~r/\A[a-zA-Z0-9][a-zA-Z0-9 ._-]{0,90}\.(?:gb|nes|sfc|md|gba|pce)\z/i, name) and
      Regex.match?(~r/\A[\x20-\x7e]{1,60}\z/, label) and
      Regex.match?(~r/\A[a-f0-9]{64}\z/, hash) and download == "/api/games/" <> id <> "/download"
  end

  defp valid_game?(_), do: false

  defp fetch(path, limit) do
    ssl = [verify: :verify_peer, cacertfile: ~c"/etc/ssl/certs/ca-certificates.crt",
      customize_hostname_check: [match_fun: :public_key.pkix_verify_hostname_match_fun(:https)]]
    opts = [ssl: ssl, timeout: 15_000, connect_timeout: 6_000, autoredirect: false]
    with {:ok, {{_, 200, _}, _, bytes}} when byte_size(bytes) <= limit <-
           :httpc.request(:get, {String.to_charlist(@origin <> path), [{~c"user-agent", ~c"PocketArcade-RG40XXV/1"}]}, opts, body_format: :binary) do
      {:ok, bytes}
    else
      _ -> {:error, :http}
    end
  end

  defp display(games) do
    lines = Enum.map(games, fn g -> [g["id"], "\t", g["englishTitle"], "\t", Integer.to_string(g["downloads"]), "\n"] end)
    atomic_write(Path.join(@ipc, "catalog.tsv"), lines)
  end
  defp status(text), do: atomic_write(Path.join(@ipc, "status"), [text, "\n"])
  defp atomic_write(path, contents) do
    tmp = path <> ".tmp"
    with :ok <- File.write(tmp, contents), do: File.rename(tmp, path)
  end
end
