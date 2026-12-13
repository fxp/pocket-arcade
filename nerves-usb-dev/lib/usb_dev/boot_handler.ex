defmodule UsbDev.BootHandler do
  @moduledoc "Recover the normal release startup after a slow system card metadata read."
  @behaviour Shoehorn.Handler
  require Logger
  alias Nerves.Runtime.{FwupOps, KV}

  @impl true
  def init(_options), do: {:ok, 3}

  @impl true
  def application_started(:usb_dev, _remaining), do: {:continue, 0}
  def application_started(_app, remaining), do: {:continue, remaining}

  @impl true
  def application_exited(:nerves_runtime, cause, remaining) when remaining > 0 do
    if metadata_timeout?(cause) do
      # Let the failed application's supervisor unwind before restarting its dependents.
      Logger.warning("System card metadata timed out. Retrying Pocket Arcade startup.")
      {:ok, _timer} = :timer.apply_after(2_000, Application, :ensure_all_started, [:usb_dev])
      {:continue, remaining - 1}
    else
      {:continue, remaining}
    end
  end

  def application_exited(_app, _cause, remaining), do: {:continue, remaining}

  defp metadata_timeout?({:timeout, {GenServer, :call, [service, _request, _timeout]}})
       when service in [KV, FwupOps], do: true
  defp metadata_timeout?(reason) when is_tuple(reason),
    do: Enum.any?(Tuple.to_list(reason), &metadata_timeout?/1)
  defp metadata_timeout?(_reason), do: false
end
