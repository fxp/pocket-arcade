defmodule UsbDev.HostKey do
  @moduledoc false
  @behaviour :ssh_server_key_api

  # NervesSSH saves the fresh Ed25519 key to system_dir before starting sshd.
  # OTP 29 expects its decoded key record, including on the very first boot.
  @impl true
  defdelegate host_key(algorithm, options), to: :ssh_file
  @impl true
  defdelegate is_auth_key(key, user, options), to: NervesSSH.Keys
end
