Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$form = New-Object Windows.Forms.Form
$form.Text = 'Subnautica 2 HWRT Cache Builder'
$form.ClientSize = New-Object Drawing.Size(660,440)
$form.StartPosition = 'CenterScreen'
$form.Font = New-Object Drawing.Font('Segoe UI',10)
function Add-Control($type,$caption,$x,$y,$w,$h) {
    $control = New-Object "Windows.Forms.$type"
    $control.Text = $caption
    $control.SetBounds($x,$y,$w,$h)
    $form.Controls.Add($control)
    $control
}
$null = Add-Control Label 'Subnautica 2 installation' 20 18 600 24
$game = Add-Control TextBox (Split-Path $PSScriptRoot -Parent) 20 45 518 26
$gameBrowse = Add-Control Button 'Browse...' 550 43 90 30
$null = Add-Control Label 'Unreal Engine 5.7.4 installation' 20 82 600 24
$editor = Add-Control TextBox 'E:\UE_5.7' 20 109 518 26
$editorBrowse = Add-Control Button 'Browse...' 550 107 90 30
$build = Add-Control Button 'Build and install' 20 153 150 34
$status = Add-Control Label 'Close the game before installing.' 185 158 455 28
$output = Add-Control TextBox '' 20 200 620 220
$output.Multiline = $true
$output.ReadOnly = $true
$output.ScrollBars = 'Vertical'
function Browse($field) {
    $dialog = New-Object Windows.Forms.FolderBrowserDialog
    try { if ($dialog.ShowDialog() -eq 'OK') { $field.Text = $dialog.SelectedPath } }
    finally { $dialog.Dispose() }
}
$gameBrowse.Add_Click({ Browse $game })
$editorBrowse.Add_Click({ Browse $editor })
$jobState = @{ Process = $null; Log = ''; Errors = ''; Shown = '' }
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 750
$timer.Add_Tick({
    $body = (Get-Content -LiteralPath $jobState.Log -Tail 250 -ErrorAction SilentlyContinue | Out-String)
    if ($body -ne $jobState.Shown) {
        $jobState.Shown = $body
        $output.Text = $body
        $output.SelectionStart = $output.TextLength
        $output.ScrollToCaret()
    }
    if ($jobState.Process.HasExited) {
        $timer.Stop()
        $build.Enabled = $true
        if ($jobState.Process.ExitCode -eq 0) { $status.Text = 'Installed. Run Launch-HWRT.cmd.' }
        else {
            $status.Text = 'Build failed. See the output below.'
            $output.AppendText((Get-Content -LiteralPath $jobState.Errors -Tail 70 -ErrorAction SilentlyContinue | Out-String))
        }
    }
})
$build.Add_Click({
    try {
        $gamePath = (Resolve-Path -LiteralPath $game.Text).Path.TrimEnd('\')
        $editorPath = (Resolve-Path -LiteralPath $editor.Text).Path.TrimEnd('\')
        $folder = Join-Path $env:LOCALAPPDATA 'HWRTCacheBuilder'
        New-Item -ItemType Directory -Path $folder -Force | Out-Null
        $id = [guid]::NewGuid().ToString('N')
        $jobState.Log = Join-Path $folder "$id.log"
        $jobState.Errors = Join-Path $folder "$id-errors.log"
        $script = Join-Path $PSScriptRoot 'Build-Cache.ps1'
        $arguments = '-NoProfile -ExecutionPolicy Bypass -File "{0}" -Game "{1}" -Editor "{2}"' -f $script,$gamePath,$editorPath
        $jobState.Process = Start-Process powershell.exe -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $jobState.Log -RedirectStandardError $jobState.Errors
        $build.Enabled = $false
        $status.Text = 'Building the shader cache...'
        $output.Clear()
        $timer.Start()
    } catch { $output.Text = $_.Exception.Message }
})
$form.Add_FormClosing({ if ($timer.Enabled) { $_.Cancel = $true; $status.Text = 'The build is still running.' } })
[void]$form.ShowDialog()
$timer.Dispose()
$form.Dispose()

