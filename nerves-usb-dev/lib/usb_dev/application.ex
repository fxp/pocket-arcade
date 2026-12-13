defmodule UsbDev.Application do
  use Application
  @host Mix.target() == :host

  @impl true
  def start(_type, _args) do
    children =
      if @host do
        []
      else
        [UsbDev.Gadget, UsbDev.DeviceServices]
      end

    Supervisor.start_link(children, strategy: :one_for_one, name: UsbDev.Supervisor)
  end

end
