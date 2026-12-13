defmodule UsbDev.DeviceServices do
  @moduledoc false
  use GenServer
  require Logger

  def start_link(_), do: GenServer.start_link(__MODULE__, nil)

  @impl true
  def init(_) do
    send(self(), :prepare)
    {:ok, nil}
  end

  @impl true
  def handle_info(:prepare, nil) do
    UsbDev.Library.initialize()
    case Supervisor.start_link([UsbDev.Scores, UsbDev.Catalog, UsbDev.Player], strategy: :one_for_one) do
      {:ok, pid} -> {:noreply, pid}
      {:error, reason} -> retry(inspect(reason))
    end
  rescue
    error in File.Error -> retry(Exception.message(error))
  end

  defp retry(reason) do
    Logger.warning("Game library: #{reason}")
    Process.send_after(self(), :prepare, 3_000)
    {:noreply, nil}
  end
end
