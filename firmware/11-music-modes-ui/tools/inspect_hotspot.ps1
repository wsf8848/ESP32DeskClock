# Read-only capability inspection. Does not start or change a hotspot or read WLAN passwords.
Add-Type -AssemblyName System.Runtime.WindowsRuntime
[Windows.Networking.Connectivity.NetworkInformation,Windows.Networking.Connectivity,ContentType=WindowsRuntime] | Out-Null
[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager,Windows.Networking.NetworkOperators,ContentType=WindowsRuntime] | Out-Null
$p=[Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
if(-not $p){throw 'No internet profile'}
$m=[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($p)
[pscustomobject]@{Profile=$p.ProfileName;Capability=[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::GetTetheringCapabilityFromConnectionProfile($p).ToString();State=$m.TetheringOperationalState.ToString() } | ConvertTo-Json
