# chord.ps1 <leave|return|cycle> — synthesises the tool's hotkeys.
# Run it elevated: injected input from a medium-IL process is blocked while an elevated window is foreground.
param([ValidateSet('leave','return','cycle','tab','wintab')][string]$What = 'leave')
Add-Type -Name K -Namespace P -MemberDefinition '[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, System.UIntPtr extra);'

# explicit vk/flag pairs, flattened: 0 = down, 2 = up
$seq = switch ($What) {
    'leave'  { 0x11,0, 0x12,0, 0x4C,0, 0x4C,2, 0x12,2, 0x11,2 }
    'return' { 0x11,0, 0x12,0, 0x08,0, 0x08,2, 0x12,2, 0x11,2 }
    'cycle'  { 0x11,0, 0x12,0, 0x09,0, 0x09,2, 0x12,2, 0x11,2 }
    'tab'    { 0x12,0, 0x09,0, 0x09,2, 0x12,2 }
    'wintab' { 0x5B,0, 0x09,0, 0x09,2, 0x5B,2 }
}
for ($i = 0; $i -lt $seq.Count; $i += 2) {
    [P.K]::keybd_event([byte]$seq[$i], 0, [uint32]$seq[$i + 1], [System.UIntPtr]::Zero)
    Start-Sleep -Milliseconds 60
}
"sent $What"
