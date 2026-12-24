# Downloads everything the build needs that isn't in the repo: OBS headers, ONNX Runtime, DirectML and the models.
# Versions are pinned and checked, so every build uses the same files. Safe to run again.
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
Set-Location $PSScriptRoot; New-Item -ItemType Directory -Force deps, bin | Out-Null
function Get-Checked($url, $file, $sha) {
	if (!(Test-Path $file) -or (Get-FileHash $file).Hash -ne $sha) {
		Write-Host "Downloading $url"; Invoke-WebRequest $url -OutFile $file -MaximumRetryCount 3 -RetryIntervalSec 5
		if ((Get-FileHash $file).Hash -ne $sha) { throw "$file doesn't match its expected hash" }
	}
}
function Expand-To($zip, $dir) { if (!(Test-Path $dir)) { New-Item -ItemType Directory $dir | Out-Null; & "$env:SystemRoot\System32\tar.exe" -xf $zip -C $dir; if ($LASTEXITCODE) { throw "can't extract $zip" } } }

Get-Checked 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.directml/1.24.4/microsoft.ml.onnxruntime.directml.1.24.4.nupkg' 'deps/ort.zip' '57e9f11b73437bef7a309496135d4c1f96b1a8e9ddba60013fa27bfc1d788681'
Get-Checked 'https://api.nuget.org/v3-flatcontainer/microsoft.ai.directml/1.15.4/microsoft.ai.directml.1.15.4.nupkg' 'deps/dml.zip' '4e7cb7ddce8cf837a7a75dc029209b520ca0101470fcdf275c1f49736a3615b9'
if (!(Test-Path deps/obs.zip)) { Invoke-WebRequest 'https://github.com/obsproject/obs-studio/archive/refs/tags/33.0.3.zip' -OutFile deps/obs.zip -MaximumRetryCount 3 -RetryIntervalSec 5 }
Expand-To deps/ort.zip deps/ort; Expand-To deps/dml.zip deps/dml; Expand-To deps/obs.zip deps/obs
Copy-Item deps/ort/runtimes/win-x64/native/onnxruntime.dll, deps/dml/bin/x64-win/DirectML.dll bin

# Inno Setup makes the installer. The portable option keeps it inside deps, with nothing installed on this PC.
Get-Checked 'https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-6.7.4.exe' 'deps/inno.exe' 'a549929319f9120716677c685535ca4671e4b937b5fdc87e2585f32d8eb30e8c'
if (!(Test-Path deps/inno/ISCC.exe)) { Start-Process -Wait (Resolve-Path deps/inno.exe) -ArgumentList '/PORTABLE=1','/VERYSILENT','/SUPPRESSMSGBOXES','/CURRENTUSER',"/DIR=`"$PWD\deps\inno`"" }
if (!(Test-Path deps/inno/ISCC.exe)) { throw 'Inno Setup did not unpack' }

foreach ($l in Get-Content data/models.sha256) {
	$sha, $name = $l -split '\s+'
	Get-Checked "https://github.com/edgiardina/pinball-vision/releases/download/models-v3/$name" "data/$name" $sha
}
Write-Host 'Ready to build'
