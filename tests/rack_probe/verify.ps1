param([Parameter(Mandatory=$true)][string]$CaptureDir)
$ErrorActionPreference = 'Stop'
$CaptureDir = (Resolve-Path -LiteralPath $CaptureDir).Path
$log = Get-Content -LiteralPath (Join-Path $CaptureDir 'log.txt')
if (!($log -match 'Probe: 432000 frames, 6750 blocks of 64') -or
    ($log -match 'Probe: v6 migration FAIL|Legacy Motive verification failed|Could not write Motive')) {
    throw 'Missing completed Rack run or failed migration; inspect log.txt'
}
$raw = [IO.File]::ReadAllBytes((Join-Path $CaptureDir 'motive-signals.f32'))
$rate = 48000
$frames = 9 * $rate
if ($raw.Length -ne 24 * $frames) { throw 'Expected nine seconds of six-channel float audio' }
$x = New-Object 'single[]' ($frames * 6)
[Buffer]::BlockCopy($raw, 0, $x, 0, $raw.Length)
$pcm = New-Object 'int16[]' $frames
$names = 'recall','play-button','independent','recall-again','commit-stop','single','commit-play'
$rows = @()
for ($i = 0; $i -lt 12000; $i++) {
    $p = 6 * $i
    if ($x[$p+1] -or $x[$p+2] -or $x[$p+5] -or !([Math]::Abs($x[$p]) -lt 5 -and
        [Math]::Abs($x[$p+3]) -le 10 -and [Math]::Abs($x[$p+4]) -le 10)) {
        throw "Non-silent or invalid preview at frame $i"
    }
}
$tuned = 0
for ($phase = 0; $phase -lt 7; $phase++) {
    $start = 12000 + 60000 * $phase
    # One frame per cable: button starts need no incoming cable; VCA adds one.
    $delay = if ($phase -eq 1) { 1 } else { 2 }
    $hits = 0
    $pulse = 0
    $changed = $false
    $run = 0
    $cycles = 0
    $gates = 0
    $energy = 0.
    $crossings = 0
    $dynMin = 10.
    $dynMax = 0.
    $last = -1
    for ($i = 0; $i -lt 60000; $i++) {
        $p = 6 * ($start + $i)
        $pitch = $x[$p]
        $trig = $x[$p+1]
        $gate = $x[$p+2]
        $dyn = $x[$p+3]
        $vel = $x[$p+4]
        $audio = $x[$p+5]
        if (!([Math]::Abs($pitch) -lt 5 -and $vel -gt 0 -and $vel -le 10 -and
              $dyn -ge 0 -and $dyn -le 10 -and [Math]::Abs($audio) -le 10)) {
            throw "Invalid signal at frame $($start+$i)"
        }
        if (($gate -ne 0 -and $gate -ne 10) -or ($trig -ne 0 -and $trig -ne 10)) {
            throw "Invalid gate or trigger voltage: $phase/$i"
        }
        if ($trig -and !$pulse) {
            if ($gate -ne 10 -or (!$hits -and $i -ne $delay)) { throw "Misaligned PLAY: $phase/$i" }
            $hits++
        } elseif ($vel -ne $x[$p-2]) { throw "VEL changed without TRIG: $phase/$i" }
        if ($trig) { $pulse++ } elseif ($pulse) {
            if ($pulse -ne 48) { throw "TRIG was $pulse frames instead of 1 ms: $phase/$i" }
            $pulse = 0
        }
        if ($gate) { $gates++; $last = $i }
        if (!$x[$p-4] -and $audio) { throw "Audio outside GATE: $phase/$i" }
        if ($phase -ge 1 -and $phase -le 3 -and $i -ge $delay) {
            $b = 6 * (12002 + $i - $delay)
            if ($pitch -ne $x[$b] -or $trig -ne $x[$b+1] -or $gate -ne $x[$b+2] -or
                $vel -ne $x[$b+4] -or ($i -gt 1200 -and $dyn -ne $x[$b+3])) {
                if ($phase -eq 3) { throw "Recall mismatch at $i" }
                $changed = $true
            }
        }
        # Compare whole cycles with 1 V/oct pitch on each sustained, constant-pitch segment.
        $rising = $audio -gt 0 -and $x[$p-1] -le 0
        if ($rising) { $crossings++ }
        if ($run -and (!$gate -or $pitch -ne $x[$p-6])) {
            if ($run -ge 1200) {
                $expectedCycles = 261.625565 * [Math]::Pow(2., $x[$p-6]) * $run / $rate
                if ([Math]::Abs($cycles - $expectedCycles) -gt 2) { throw "Pitch mismatch: $phase/$i" }
                if ($x[$p-6] -ne 0) { $tuned++ }
            }
            $run = 0
            $cycles = 0
        }
        if ($gate) {
            $run++
            if ($rising) { $cycles++ }
        }
        $energy += $audio * $audio
        $dynMin = [Math]::Min($dynMin, [double]$dyn)
        $dynMax = [Math]::Max($dynMax, [double]$dyn)
        $pcm[$start + $i] = [int16](1000 * $audio)
    }
    $expected = if ($phase -in 4,5) { 1 } else { 16 }
    if ($hits -ne $expected -or $pulse -or $last -ge ($rate + $delay) -or $energy -lt 1) {
        throw "Incorrect trigger count, terminal time or missing audio: $phase ($hits, $last, $energy)"
    }
    if ($phase -in 1,2 -and !$changed) { throw "Variation did not change the performance: $phase" }
    if ($phase -eq 4 -and ($gates -ne 96 -or $last -ne 97)) { throw 'COMMIT did not stop at the edge' }
    if ($phase -eq 5) {
        $hz = 261.625565 * [Math]::Pow(2., $pitch)
        if ($gates -ne $rate -or [Math]::Abs($crossings - $hz) -gt 2) {
            throw "Single note duration or tuning mismatch: $gates frames, $crossings crossings vs $hz Hz"
        }
    }
    if ($phase -ne 4 -and $dynMax -le $dynMin) { throw "Static DYN at phase $phase" }
    $rows += [pscustomobject]@{stage=$names[$phase]; triggers=$hits; cable_frames=$delay;
        gate_frames=$gates; last_gate=$last; min_dyn_v=$dynMin; max_dyn_v=$dynMax;
        rms_v=[Math]::Sqrt($energy / 60000); rising_zero_crossings=$crossings; last_pitch_v=$pitch}
}
if (!$tuned) { throw 'No nonzero pitch CV verified against oscillator output' }
"Verified $tuned sustained segments at nonzero V/OCT."
$rows | Export-Csv -NoTypeInformation -Encoding ASCII (Join-Path $CaptureDir 'signal-summary.csv')
$rows | Format-Table stage,triggers,gate_frames,last_gate,rms_v,rising_zero_crossings,last_pitch_v
$wav = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $CaptureDir 'motive-rack-output.wav')))
try {
    $wav.Write([Text.Encoding]::ASCII.GetBytes('RIFF'))
    $wav.Write([int](36 + 2 * $frames))
    $wav.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
    $wav.Write([int]16)
    $wav.Write([int16]1)
    $wav.Write([int16]1)
    $wav.Write([int]$rate)
    $wav.Write([int](2 * $rate))
    $wav.Write([int16]2)
    $wav.Write([int16]16)
    $wav.Write([Text.Encoding]::ASCII.GetBytes('data'))
    $wav.Write([int](2 * $frames))
    $bytes = New-Object 'byte[]' ($frames * 2)
    [Buffer]::BlockCopy($pcm, 0, $bytes, 0, $bytes.Length)
    $wav.Write($bytes)
} finally { $wav.Dispose() }
