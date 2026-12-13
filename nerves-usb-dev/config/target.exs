import Config

config :logger, backends: [RingLogger]
config :shoehorn, init: [:nerves_runtime, :nerves_pack], handler: UsbDev.BootHandler
config :nerves_runtime, startup_guard_enabled: true
config :nerves, :erlinit, update_clock: true

key = System.get_env("RG40XXV_SSH_PUBLIC_KEY") || Path.expand("~/.ssh/id_ed25519.pub")
config :nerves_ssh,
  authorized_keys: [File.read!(key)],
  system_dir: "/data/nerves_ssh",
  daemon_option_overrides: [key_cb: {UsbDev.HostKey, [name: NervesSSH]}]

config :vintage_net, config: [{"usb0", %{type: VintageNetDirect}}]
config :mdns_lite, hosts: [:hostname, "rg40xxv"], ttl: 120,
  services: [%{protocol: "ssh", transport: "tcp", port: 22}]
