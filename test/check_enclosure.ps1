param(
    [string]$OpenScad = 'C:\tools\openscad\OpenSCAD-2026.10.27-x86-64\openscad.com'
)

$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot '..\docs\moorsensor_gehaeuse.scad'
if (-not (Test-Path $OpenScad)) { throw "OpenSCAD not found: $OpenScad" }

function Get-FaceRoot([int[]]$Parents, [int]$Face) {
    while ($Parents[$Face] -ne $Face) {
        $Parents[$Face] = $Parents[$Parents[$Face]]
        $Face = $Parents[$Face]
    }
    return $Face
}

function Get-MeshComponents([string]$Path) {
    $stream = [System.IO.File]::OpenRead($Path)
    $reader = [System.IO.BinaryReader]::new($stream)
    try {
        [void]$reader.ReadBytes(80)
        $faceCount = $reader.ReadUInt32()
        if ($faceCount -eq 0 -or $stream.Length -ne 84L + 50L * $faceCount) {
            throw "Invalid binary STL: $Path"
        }
        $parents = [int[]]::new($faceCount)
        for ($face = 0; $face -lt $faceCount; $face++) { $parents[$face] = $face }
        $edges = [System.Collections.Generic.Dictionary[string,int[]]]::new()
        for ($face = 0; $face -lt $faceCount; $face++) {
            [void]$reader.ReadBytes(12)
            $vertices = for ($vertex = 0; $vertex -lt 3; $vertex++) {
                [int[]]$coordinateBits = for ($axis = 0; $axis -lt 3; $axis++) {
                    $value = $reader.ReadInt32()
                    if ($value -eq [int]::MinValue) { 0 } else { $value }
                }
                [string]::Join(':', $coordinateBits)
            }
            [void]$reader.ReadUInt16()
            for ($edge = 0; $edge -lt 3; $edge++) {
                $firstVertex = $vertices[$edge]
                $secondVertex = $vertices[($edge + 1) % 3]
                $edgeKey = if ([string]::CompareOrdinal($firstVertex, $secondVertex) -lt 0) {
                    "$firstVertex|$secondVertex"
                } else {
                    "$secondVertex|$firstVertex"
                }
                if ($edges.ContainsKey($edgeKey)) {
                    $record = $edges[$edgeKey]
                    $record[1]++
                    $firstRoot = Get-FaceRoot $parents $face
                    $secondRoot = Get-FaceRoot $parents $record[0]
                    $parents[$firstRoot] = $secondRoot
                } else {
                    $edges.Add($edgeKey, [int[]]@($face, 1))
                }
            }
        }
        foreach ($record in $edges.Values) {
            if ($record[1] -ne 2) { throw "Open or non-manifold STL edge: $Path" }
        }
        $roots = [System.Collections.Generic.HashSet[int]]::new()
        for ($face = 0; $face -lt $faceCount; $face++) {
            [void]$roots.Add((Get-FaceRoot $parents $face))
        }
        return $roots.Count
    } finally {
        $reader.Dispose()
        $stream.Dispose()
    }
}

$parts = @(
    'soil_chamber', 'sensor_post_test', 'ground_ring', 'sensor_tray', 'vent_plug',
    'cable_grommet', 'top_grommet', 'chamber_gasket', 'body_gasket',
    'top_gasket', 'display_gasket', 'hinge_pin', 'electronics_shell',
    'board_tray', 'rear_saddle', 'display_pod', 'display_backplate',
    'display_lid', 'top_cap', 'sensor_hood', 'gps_radome', 'soil_probe_guide',
    'assembly'
)

foreach ($part in $parts) {
    $prefix = Join-Path ([System.IO.Path]::GetTempPath()) "moorsensor_check_$part"
    $arguments = @(
        '--backend', 'Manifold', '--hardwarnings', '--summary', 'all',
        '--summary-file', "$prefix.json", '--export-format', 'binstl',
        '-D', "part_to_render=`"$part`"", '-o', "$prefix.stl", $source
    )
    if ($part -eq 'display_lid') { $arguments += @('-D', 'display_lid_open_angle=60') }
    $renderOutput = & $OpenScad @arguments 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Render failed: $part`n$renderOutput" }
    $summary = Get-Content "$prefix.json" -Raw | ConvertFrom-Json
    $bounds = $summary.geometry.bounding_box
    if (-not $summary.geometry.simple) { throw "Non-simple geometry: $part" }
    if ($part -ne 'assembly') {
        if ([Math]::Abs($bounds.min[2]) -gt 0.001) { throw "Part is not on Z=0: $part" }
        if ($bounds.size[0] -gt 250 -or $bounds.size[1] -gt 250 -or $bounds.size[2] -gt 250) {
            throw "Part exceeds default 250 mm print volume: $part"
        }
    }
    $components = Get-MeshComponents "$prefix.stl"
    if ($part -ne 'assembly' -and $components -ne 1) {
        throw "Part contains $components disconnected meshes: $part"
    }
    Write-Output ('{0,-20} Zmin={1,7:F3} Size={2,7:F2}/{3,7:F2}/{4,7:F2} Meshes={5}' -f
        $part, $bounds.min[2], $bounds.size[0], $bounds.size[1], $bounds.size[2], $components)
}
foreach ($invalidCase in @(
    @{Name='top_mount_seal_collision'; Part='top_cap'; Override='top_cap_mount_offset_x=30.5'},
    @{Name='internal_tube_mount'; Part='electronics_shell'; Override='electronics_shell_mount_bolt_radius=24'},
    @{Name='flange_too_small'; Part='electronics_shell'; Override='electronics_shell_flange_diameter=79'; Expected='Flanschdurchmesser muss groesser als 79 mm sein'},
    @{Name='sensor_post_drills_roof'; Part='soil_chamber'; Override='soil_chamber_sensor_post_pilot_depth=12'}
)) {
    $arguments = @(
        '--backend', 'Manifold', '--hardwarnings', '--export-format', 'binstl',
        '-D', "part_to_render=`"$($invalidCase.Part)`"", '-D', $invalidCase.Override,
        '-o', (Join-Path ([System.IO.Path]::GetTempPath()) "moorsensor_invalid_$($invalidCase.Name).stl"),
        $source
    )
    $renderOutput = & $OpenScad @arguments 2>&1
    if ($LASTEXITCODE -eq 0 -or ($renderOutput -join "`n") -notmatch 'ERROR: Assertion') {
        throw "Unsafe mounting parameters were not rejected: $($invalidCase.Name)`n$renderOutput"
    }
    if ($invalidCase.Expected -and ($renderOutput -join "`n") -notmatch [regex]::Escape($invalidCase.Expected)) {
        throw "Expected actionable assertion message missing: $($invalidCase.Name)`n$renderOutput"
    }
    Write-Output "Rejected unsafe parameters: $($invalidCase.Name)"
}
$parameterPath = Join-Path ([System.IO.Path]::GetTempPath()) 'moorsensor_customizer.param'
foreach ($clearanceCase in @(
    @{Name='hinge_0'; Check='hinge'; Angle=0},
    @{Name='hinge_30'; Check='hinge'; Angle=30},
    @{Name='hinge_60'; Check='hinge'; Angle=60},
    @{Name='hinge_90'; Check='hinge'; Angle=90},
    @{Name='hinge_110'; Check='hinge'; Angle=110},
    @{Name='board_tube'; Check='board_tube'; Angle=0},
    @{Name='board_envelope'; Check='board_envelope'; Angle=0},
    @{Name='display_envelope'; Check='display_envelope'; Angle=0},
    @{Name='cap_hood'; Check='cap_hood'; Angle=0},
    @{Name='cap_sensor'; Check='cap_sensor'; Angle=0},
    @{Name='saddle_tube'; Check='saddle_tube'; Angle=0}
)) {
    $prefix = Join-Path ([System.IO.Path]::GetTempPath()) "moorsensor_clearance_$($clearanceCase.Name)"
    $renderOutput = & $OpenScad --backend Manifold --hardwarnings --summary all --summary-file "$prefix.json" `
        --export-format binstl -D "clearance_check=`"$($clearanceCase.Check)`"" `
        -D "clearance_check_angle=$($clearanceCase.Angle)" -o "$prefix.stl" $source 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Clearance render failed: $($clearanceCase.Name)`n$renderOutput" }
    $bounds = (Get-Content "$prefix.json" -Raw | ConvertFrom-Json).geometry.bounding_box
    foreach ($axis in @(0,1,2)) {
        if ([Math]::Abs($bounds.min[$axis] - 200) -gt 0.001 -or [Math]::Abs($bounds.max[$axis] - 201) -gt 0.001) {
            throw "Geometry collision: $($clearanceCase.Name)"
        }
    }
    if ((Get-MeshComponents "$prefix.stl") -ne 1) { throw "Unexpected clearance mesh: $($clearanceCase.Name)" }
    Write-Output "PASS: clearance $($clearanceCase.Name)"
}
$renderOutput = & $OpenScad --hardwarnings -o $parameterPath $source 2>&1
if ($LASTEXITCODE -ne 0) { throw "Customizer export failed: $renderOutput" }
$parameters = (Get-Content $parameterPath -Raw | ConvertFrom-Json).parameters
foreach ($expectedParameter in @{
    'soil_chamber_sensor_post_base_diameter'='Messhaube - Sensorstuetzen';
    'electronics_shell_flange_diameter'='Elektronikrohr - Electronics Shell';
    'top_cap_mount_offset_x'='Elektronikdeckel - Top Cap';
    'render_circle_segments'='Drucker und gemeinsame Passungen'
    'display_pod_frame_bolt_offset_x'='Displaygehaeuse - Display Pod'
}.GetEnumerator()) {
    $entry = @($parameters | Where-Object { $_.name -eq $expectedParameter.Key })
    if ($entry.Count -ne 1 -or $entry[0].group -ne $expectedParameter.Value) {
        throw "Missing or incorrectly grouped Customizer parameter: $($expectedParameter.Key)"
    }
}
foreach ($hiddenName in @('sensor_tray_mount_height','electronics_shell_inner_diameter','soil_chamber_outer_diameter',
                         'clearance_check','clearance_check_angle')) {
    if ($parameters.name -contains $hiddenName) { throw "Derived parameter should be hidden: $hiddenName" }
}
Write-Output 'PASS: 22 print parts and assembly; STL topology, print bounds, four guards, eleven clearances and Customizer groups checked.'