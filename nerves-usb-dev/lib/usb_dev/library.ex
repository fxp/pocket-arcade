defmodule UsbDev.Library do
  @moduledoc "Persistent game library and atomic SFTP upload publication."
  @root "/data/pocket-arcade"
  @max_size 8 * 1024 * 1024

  def catalog_version, do: 4

  def systems, do: ~w(GB FC SFC MD GBA PCE)

  def initialize(root \\ @root) do
    File.mkdir_p!(Path.join(root, "incoming"))
    for system <- systems(), do: File.mkdir_p!(Path.join([root,"Roms",system]))
    seed_games(root)
    File.write!(Path.join(root, "device-id"), "RG40XXV-POCKET-ARCADE-v1\n")
  end

  defp seed_games(root) do
    marker = Path.join(root, ".seeded-v1")
    unless File.exists?(marker) do
      for source <- Path.wildcard("/usr/local/share/pocket-games/*.gb") do
        dest = Path.join([root, "Roms/GB", Path.basename(source)])
        temp = Path.join(root, ".seed.tmp")
        File.cp!(source, temp)
        case File.ln(temp, dest) do
          :ok -> :ok
          {:error, :eexist} -> :ok
          {:error, reason} -> raise File.Error, reason: reason, action: "seed game", path: dest
        end
        File.rm!(temp)
      end
      File.write!(marker, "1\n")
    end
  end

  def install(token, name, checksum), do: install(@root, token, name, checksum)

  def install(root, token, name, checksum) do
    with true <- Regex.match?(~r/\A[a-f0-9]{32}\z/, token),
         true <- Regex.match?(~r/\A[a-f0-9]{64}\z/, checksum),
         true <- valid_name?(name),
         stage = Path.join([root, "incoming", token <> ".part"]),
         {:ok, %{type: :regular, size: size}} when size in 16..33554432 <- File.lstat(stage),
         true <- size <= @max_size or String.downcase(Path.extname(name)) == ".gba",
         {:ok, bytes} <- File.read(stage),
         {:ok, platform} <- platform(name, bytes),
         ^checksum <- :crypto.hash(:sha256, bytes) |> Base.encode16(case: :lower),
         :ok <- File.rename(stage, Path.join([root,"Roms",platform,name])) do
      "ok " <> checksum
    else
      _ -> "error invalid upload"
    end
  end

  defp platform(name, bytes) do
    case {Path.extname(name) |> String.downcase(), bytes} do
      {".gb", data} when byte_size(data)>=32768 -> {:ok,"GB"}
      {".nes", <<"NES",26,prg,chr,flags,_rest::binary>>} when prg>0 ->
        length=16+prg*16384+chr*8192+if(Bitwise.band(flags,4)==4,do: 512,else: 0)
        if byte_size(bytes)==length, do: {:ok,"FC"}, else: :invalid
      {".gba", data} when byte_size(data)>=192 ->
        header = binary_part(data,0xa0,29)
        check = Bitwise.band(-0x19-Enum.sum(:binary.bin_to_list(header)),255)
        if :binary.at(data,0xb2)==0x96 and :binary.at(data,0xbd)==check, do: {:ok,"GBA"}, else: :invalid
      {".pce", data} when byte_size(data)>=8192 and rem(byte_size(data),8192)==0 -> {:ok,"PCE"}
      {".md", <<_vectors::binary-size(256), "SEGA", _::binary>>} when byte_size(bytes)>=512 -> {:ok,"MD"}
      {".sfc", data} ->
        if Enum.any?([0x7fc0,0xffc0,0x40ffc0], &sfc_header?(data,&1)), do: {:ok,"SFC"}, else: :invalid
      _ -> :invalid
    end
  end

  defp sfc_header?(data, offset) when byte_size(data)>=offset+64 do
    mode = :binary.at(data,offset+21)
    mode in [0x20,0x21,0x22,0x23,0x25,0x30,0x31,0x32,0x35] and :binary.at(data,offset+61)>=0x80
  end
  defp sfc_header?(_, _), do: false

  defp valid_name?(name) do
    String.valid?(name) and byte_size(name) <= 255 and
      not String.starts_with?(name, ".") and
      not Regex.match?(~r/[[:cntrl:]\\\/]/u, name) and
      String.ends_with?(String.downcase(name), [".gb",".nes",".sfc",".md",".gba",".pce"])
  end
end
