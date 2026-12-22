# Screenshot of the test OBS window only
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class W{[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr d,uint f);[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r);public struct R{public int l,t,r,b;}}'
$p = Get-Process obs64 | ? { $_.Path -like '*pinball-vision*' }; $r = New-Object W+R; [void][W]::GetWindowRect($p.MainWindowHandle, [ref]$r)
$b = New-Object Drawing.Bitmap ($r.r-$r.l), ($r.b-$r.t); $g = [Drawing.Graphics]::FromImage($b); $h = $g.GetHdc(); [void][W]::PrintWindow($p.MainWindowHandle, $h, 2); $g.ReleaseHdc($h); $b.Save($args[0])
