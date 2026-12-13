defmodule UsbDev.Gadget do
  @moduledoc "Keep the USB Ethernet function bound as the controller becomes available."
  use GenServer
  require Logger

  def start_link(_), do: GenServer.start_link(__MODULE__, nil)

  @impl true
  def init(_) do
    send(self(), :bind)
    {:ok, nil}
  end

  @impl true
  def handle_info(:bind, previous) do
    result = reconcile("/sys")
    if result != previous and result != :ok, do: Logger.info("USB gadget: #{inspect(result)}")
    Process.send_after(self(), :bind, if(result == :ok, do: 10_000, else: 2_000))
    {:noreply, result}
  end

  def reconcile(sys) do
    config = Path.join(sys, "kernel/config")
    unless File.dir?(Path.join(config, "usb_gadget")) do
      File.mkdir_p!(config)
      case System.cmd("/bin/mount", ["-t", "configfs", "configfs", config], stderr_to_stdout: true) do
        {_, 0} -> :ok
        {reason, _} -> raise "configfs: #{reason}"
      end
    end
    gadget = Path.join(config, "usb_gadget/rg40xxv")
    File.mkdir_p!(gadget)
    if String.trim(File.read!(Path.join(gadget, "UDC"))) == "" do
      bind(gadget, Path.wildcard(Path.join(sys, "class/udc/*")))
    else
      :ok
    end
  rescue
    e in [File.Error, RuntimeError] -> {:error, Exception.message(e)}
  end

  defp bind(_, []), do: {:error, :awaiting_controller}
  defp bind(gadget, [controller | _]) do
    function = Path.join(gadget, "functions/ecm.usb0")
    config = Path.join(gadget, "configs/c.1")
    strings = Path.join(gadget, "strings/0x409")
    File.mkdir_p!(function)
    restore_ethernet_addresses(function)
    File.mkdir_p!(Path.join(config, "strings/0x409"))
    File.mkdir_p!(strings)
    for {name, value} <- [
      {"idVendor", "0x1d6b"}, {"idProduct", "0x0104"},
      {"strings/0x409/manufacturer", "Nerves"}, {"strings/0x409/product", "RG40XXV USB development"},
      {"strings/0x409/serialnumber", "RG40XXV-USB-DEV"},
      {"configs/c.1/strings/0x409/configuration", "Pocket Arcade USB Ethernet"}
    ], do: File.write!(Path.join(gadget, name), value)
    link = Path.join(config, "ecm.usb0")
    unless File.exists?(link), do: File.ln_s!(function, link)
    File.write!(Path.join(gadget, "UDC"), Path.basename(controller))
  end

  # Keep the MAC pair assigned to this card so the Mac can recognize it after an A/B update.
  defp restore_ethernet_addresses(function) do
    names = ["dev_addr", "host_addr"]
    file = "/data/pocket-arcade/usb-ethernet-addresses"
    saved = case File.read(file) do
      {:ok, text} -> String.split(text)
      _ -> []
    end

    if length(saved) == 2 and Enum.all?(saved, &Regex.match?(~r/\A(?:[0-9a-f]{2}:){5}[0-9a-f]{2}\z/, &1)) do
      for {name, address} <- Enum.zip(names, saved), do: File.write!(Path.join(function, name), address)
    else
      addresses = Enum.map(names, fn name ->
        File.read!(Path.join(function, name)) |> :binary.split(<<0>>) |> hd() |> String.trim()
      end)
      with :ok <- File.mkdir_p(Path.dirname(file)),
           :ok <- File.write(file <> ".tmp", Enum.join(addresses, "\n"), [:sync]),
           do: File.rename(file <> ".tmp", file)
    end
  end

end
