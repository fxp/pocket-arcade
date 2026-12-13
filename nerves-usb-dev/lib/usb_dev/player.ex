defmodule UsbDev.Player do
  use GenServer
  require Logger

  def start_link(_), do: GenServer.start_link(__MODULE__, nil)

  @impl true
  def init(_) do
    send(self(), :launch)
    {:ok, nil}
  end

  @impl true
  def handle_info(:launch, _) do
    port = Port.open({:spawn_executable, ~c"/usr/local/bin/pocket-player"},
      [:binary, :exit_status, :stderr_to_stdout, args: [~c"/data/pocket-arcade/Roms/GB"]])
    {:noreply, port}
  end

  def handle_info({port, {:data, msg}}, port) do
    Logger.info("[player] " <> String.trim(msg))
    {:noreply, port}
  end

  def handle_info({port, {:exit_status, _}}, port) do
    Process.send_after(self(), :launch, 3000)
    {:noreply, nil}
  end
end
