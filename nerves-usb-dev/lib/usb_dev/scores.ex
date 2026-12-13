defmodule UsbDev.Scores do
  @moduledoc "Synchronizes signed personal bests. The device key and unsent records survive power loss."
  use GenServer
  @root "/data/pocket-arcade/scores"
  @games ~w(sunwire-sprint moonbell-circuit reef-runner prism-crossing orchard-coil harbor-breaker dock-shift mist-atlas lantern-grove echo-buoys starline-courier)
  @origin Application.compile_env(:usb_dev, :store_origin, "https://pocket-arcade-rg.chopinfeng.chatgpt.site")
  def start_link(_), do: GenServer.start_link(__MODULE__, nil, name: __MODULE__)

  @impl true
  def init(_) do
    for folder <- ["best","sent","boards"], do: File.mkdir_p!(Path.join(@root,folder))
    File.chmod!(@root,0o700)
    key = Path.join(@root,"identity")
    unless File.exists?(key) do
      {_pub,seed}=:crypto.generate_key(:eddsa,:ed25519)
      atomic(key,seed)
      File.chmod!(key,0o600)
    end
    keys=:crypto.generate_key(:eddsa,:ed25519,File.read!(key))
    Process.send_after(self(),:sync,5_000)
    {:ok,keys}
  end

  defp atomic(path,bytes) do
    tmp=path<>".tmp"
    File.write!(tmp,bytes,[:binary,:sync])
    File.rename!(tmp,path)
  end
  defp number(group,game) do
    with {:ok,body}<-File.read(Path.join([@root,group,game])),
         {n,""}<-Integer.parse(String.trim(body)) do n else _->0 end
  end
  defp pending({pub,seed}) do
    for game<-@games, best=number("best",game), best>number("sent",game) do
      sig=:crypto.sign(:eddsa,:none,"PocketArcade/1\n#{game}\n#{best}\n",[seed,:ed25519])
      %{game: game,score: best,player: Base.encode16(pub,case: :lower),signature: Base.encode16(sig,case: :lower)}
    end
  end
  def pending_json, do: GenServer.call(__MODULE__,:pending,60_000)
  def acknowledge(game,score,player), do: GenServer.call(__MODULE__,{:ack,game,score,player},60_000)
  def cache_boards(json), do: GenServer.call(__MODULE__,{:boards,json},60_000)
  def refresh_board(game), do: GenServer.cast(__MODULE__,{:refresh,game})

  defp mark(game,score,player,{pub,_}) do
    if game in @games and player==Base.encode16(pub,case: :lower) and is_integer(score) and score>0 and score<=number("best",game) do
      if score>number("sent",game), do: atomic(Path.join([@root,"sent",game]),Integer.to_string(score))
      :ok
    else
      :invalid
    end
  end
  defp cache(%{"game"=>game,"players"=>players}) when game in @games and is_list(players) and length(players)<=50 do
    if Enum.all?(players, fn
      %{"player"=>p,"rank"=>r,"score"=>s} when is_binary(p) and is_integer(r) and r>0 and is_integer(s) and s>0 -> Regex.match?(~r/\A[0-9A-F]{10}\z/,p)
      _ -> false
    end) do
      atomic(Path.join([@root,"boards",game]), Enum.map(players,fn r->"#{r["rank"]} #{r["player"]} #{r["score"]}\n" end))
      :ok
    else
      :invalid
    end
  end
  defp cache(_), do: :invalid
  defp http(method,path,body) do
    url=String.to_charlist(@origin<>path)
    headers=[{~c"user-agent",~c"PocketArcade-RG40XXV/2"}]
    request=if method==:post, do: {url,headers,~c"application/json",body}, else: {url,headers}
    tls=[verify: :verify_peer,cacertfile: ~c"/etc/ssl/certs/ca-certificates.crt",
         customize_hostname_check: [match_fun: :public_key.pkix_verify_hostname_match_fun(:https)]]
    with {:ok,{{_,200,_},_,bytes}} when byte_size(bytes)<=65536 <-
         :httpc.request(method,request,[ssl: tls,connect_timeout: 2500,timeout: 5000,autoredirect: false],body_format: :binary) do
      {:ok,:json.decode(bytes)}
    else
      _->:offline
    end
  rescue
    _->:offline
  end

  @impl true
  def handle_call(:pending,_from,keys), do: {:reply,pending(keys)|>:json.encode()|>IO.iodata_to_binary(),keys}
  def handle_call({:ack,g,n,p},_from,keys), do: {:reply,mark(g,n,p,keys),keys}
  def handle_call({:boards,json},_from,keys) do
    reply=try do
      case :json.decode(json) do
        list when is_list(list) and length(list)<=length(@games) -> if Enum.all?(list,&(cache(&1)==:ok)), do: :ok, else: :invalid
        _ -> :invalid
      end
    rescue
      _->:invalid
    end
    {:reply,reply,keys}
  end
  @impl true
  def handle_cast({:refresh,game},keys) when game in @games do
    with {:ok,board}<-http(:get,"/api/scores?game="<>game,nil), do: cache(board)
    {:noreply,keys}
  end
  def handle_cast(_,keys), do: {:noreply,keys}
  @impl true
  def handle_info(:sync,keys) do
    Enum.reduce_while(pending(keys),nil,fn row,_ ->
      case http(:post,"/api/scores",:json.encode(row)|>IO.iodata_to_binary()) do
        {:ok,%{"game"=>g,"best"=>n,"player"=>p}} when g==row.game and p==row.player and is_integer(n) and n>=row.score ->
          mark(g,row.score,p,keys)
          refresh_board(g)
          {:cont,nil}
        _ -> {:halt,nil}
      end
    end)
    Process.send_after(self(),:sync,30_000)
    {:noreply,keys}
  end
end
