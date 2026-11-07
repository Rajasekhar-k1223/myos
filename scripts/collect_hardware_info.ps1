<#
.SYNOPSIS
    ELSEA OS Hardware Audit Information Collection Script (Sprint 5 Phase 1)
    Non-destructive read-only hardware telemetry collection for Intel Core Ultra 7 255H target.

.DESCRIPTION
    Queries system information, CPU features, UEFI/BIOS configuration, PCI/PCIe device inventory,
    USB controllers and devices, NVMe/SATA storage, displays, and input device topology.
    Does NOT modify firmware settings, disk partitions, bootloaders, or registry settings.

.OUTPUTS
    hardware_inventory_host.json
    hardware_inventory_host.md
#>

Write-Host "=======================================================" -ForegroundColor Cyan
Write-Host "  ELSEA OS – Bare-Metal Hardware Telemetry Collector   " -ForegroundColor Cyan
Write-Host "=======================================================" -ForegroundColor Cyan
Write-Host "Running read-only hardware audit..." -ForegroundColor Yellow

$ErrorActionPreference = "SilentlyContinue"

# 1. System & Motherboard
Write-Host "[1/8] Collecting System and Motherboard Information..." -ForegroundColor Green
$sys = Get-CimInstance Win32_ComputerSystem
$baseboard = Get-CimInstance Win32_BaseBoard
$bios = Get-CimInstance Win32_BIOS

$secureBootStatus = "Unknown"
try {
    if (Confirm-SecureBootUEFI) { $secureBootStatus = "Enabled" } else { $secureBootStatus = "Disabled" }
} catch {
    $secureBootStatus = "Not Supported / Legacy BIOS"
}

# 2. Processor (CPU)
Write-Host "[2/8] Collecting Processor Architecture..." -ForegroundColor Green
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1

# 3. Memory (RAM)
Write-Host "[3/8] Collecting Physical Memory Topology..." -ForegroundColor Green
$ramModules = Get-CimInstance Win32_PhysicalMemory
$totalRamBytes = 0
foreach ($m in $ramModules) { $totalRamBytes += [int64]$m.Capacity }
$totalRamGB = [math]::Round($totalRamBytes / 1GB, 2)

# 4. Display & Graphics
Write-Host "[4/8] Collecting Display & GPU Adapters..." -ForegroundColor Green
$gpus = Get-CimInstance Win32_VideoController | Select-Object Name, VideoProcessor, DriverVersion, CurrentHorizontalResolution, CurrentVerticalResolution, CurrentBitsPerPixel

# 5. Storage & NVMe Controllers
Write-Host "[5/8] Collecting Storage Controllers & Drives..." -ForegroundColor Green
$disks = Get-CimInstance Win32_DiskDrive | Select-Object Model, InterfaceType, Size, Partitions, PNPDeviceID
$scsiControllers = Get-CimInstance Win32_SCSIController | Select-Object Name, Manufacturer, DeviceID

# 6. USB Controllers & Topology
Write-Host "[6/8] Collecting USB Controller & Root Hub Topology..." -ForegroundColor Green
$usbControllers = Get-CimInstance Win32_USBController | Select-Object Name, Manufacturer, DeviceID

# 7. Input Devices (Keyboard, Mouse, Touchpad, I2C HID)
Write-Host "[7/8] Collecting Input Devices (Keyboard / Pointing / I2C)..." -ForegroundColor Green
$keyboards = Get-CimInstance Win32_Keyboard | Select-Object Description, DeviceID, PNPDeviceID
$mice = Get-CimInstance Win32_PointingDevice | Select-Object Description, DeviceID, PNPDeviceID
$i2cDevices = Get-PnpDevice | Where-Object { $_.InstanceId -like "*I2C*" -or $_.Class -eq "HIDClass" } | Select-Object FriendlyName, InstanceId, Status -First 20

# 8. PCI / PCIe Complete Device Inventory
Write-Host "[8/8] Collecting PCI/PCIe Device Inventory..." -ForegroundColor Green
$pciDevices = Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -like "PCI\*" } | Select-Object FriendlyName, InstanceId, Class, Status

# Compile Telemetry Report Object
$auditData = [PSCustomObject]@{
    Timestamp = (Get-Date).ToString("yyyy-MM-ddTHH:mm:ssZ")
    System = [PSCustomObject]@{
        Manufacturer = $sys.Manufacturer
        Model        = $sys.Model
        SystemType   = $sys.SystemType
        Motherboard  = "$($baseboard.Manufacturer) $($baseboard.Product)"
        BIOSVersion  = $bios.SMBIOSBIOSVersion
        BIOSRelease  = $bios.ReleaseDate
        SecureBoot   = $secureBootStatus
    }
    Processor = [PSCustomObject]@{
        Name             = $cpu.Name
        Description      = $cpu.Description
        NumberOfCores    = $cpu.NumberOfCores
        LogicalProcessors= $cpu.NumberOfLogicalProcessors
        MaxClockSpeedMHz = $cpu.MaxClockSpeed
        Architecture     = "x86-64 / AMD64"
    }
    Memory = [PSCustomObject]@{
        TotalCapacityGB  = $totalRamGB
        ModuleCount      = $ramModules.Count
        Modules          = $ramModules | Select-Object Manufacturer, PartNumber, Speed, @{Name="CapacityGB"; Expression={[math]::Round($_.Capacity / 1GB, 2)}}
    }
    Graphics = $gpus
    Storage = [PSCustomObject]@{
        Controllers = $scsiControllers
        Drives      = $disks
    }
    USBControllers = $usbControllers
    Input = [PSCustomObject]@{
        Keyboards       = $keyboards
        PointingDevices = $mice
        I2CHIDDevices   = $i2cDevices
    }
    PCIDevices = $pciDevices
}

# Export to JSON
$jsonPath = Join-Path -Path $PSScriptRoot -ChildPath "hardware_inventory_host.json"
$auditData | ConvertTo-Json -Depth 6 | Out-File -FilePath $jsonPath -Encoding utf8

# Export to Markdown
$mdPath = Join-Path -Path $PSScriptRoot -ChildPath "hardware_inventory_host.md"
$mdContent = @"
# ELSEA OS – Physical Hardware Telemetry Report
**Generated:** $($auditData.Timestamp)
**Target Platform:** Intel Core Ultra 7 255H (Meteor Lake)

## 1. System & Firmware
- **System Model:** $($auditData.System.Manufacturer) $($auditData.System.Model)
- **Motherboard:** $($auditData.System.Motherboard)
- **BIOS/UEFI Version:** $($auditData.System.BIOSVersion) ($($auditData.System.BIOSRelease))
- **Secure Boot:** $($auditData.System.SecureBoot)

## 2. Processor
- **CPU:** $($auditData.Processor.Name)
- **Cores / Threads:** $($auditData.Processor.NumberOfCores) cores / $($auditData.Processor.LogicalProcessors) threads
- **Base Clock:** $($auditData.Processor.MaxClockSpeedMHz) MHz

## 3. Memory
- **Total Physical RAM:** $($auditData.Memory.TotalCapacityGB) GB
- **Module Count:** $($auditData.Memory.ModuleCount)

## 4. Graphics & Display
$($auditData.Graphics | ForEach-Object { "- **$($_.Name)**: Resolution: $($_.CurrentHorizontalResolution)x$($_.CurrentVerticalResolution), Driver: $($_.DriverVersion)" } | Out-String)

## 5. Storage Controllers
$($auditData.Storage.Controllers | ForEach-Object { "- **$($_.Name)** ($($_.Manufacturer)) [DeviceID: $($_.DeviceID)]" } | Out-String)

## 6. Physical Drives
$($auditData.Storage.Drives | ForEach-Object { "- **$($_.Model)** ($($_.InterfaceType)): $([math]::Round($_.Size / 1GB, 2)) GB, Partitions: $($_.Partitions)" } | Out-String)

## 7. USB Host Controllers
$($auditData.USBControllers | ForEach-Object { "- **$($_.Name)**: $($_.DeviceID)" } | Out-String)

## 8. Input Devices
### Keyboards:
$($auditData.Input.Keyboards | ForEach-Object { "- $($_.Description) [PNP: $($_.PNPDeviceID)]" } | Out-String)
### Pointing Devices:
$($auditData.Input.PointingDevices | ForEach-Object { "- $($_.Description) [PNP: $($_.PNPDeviceID)]" } | Out-String)
"@

$mdContent | Out-File -FilePath $mdPath -Encoding utf8

Write-Host "Audit Complete!" -ForegroundColor Green
Write-Host "Results saved to:" -ForegroundColor Cyan
Write-Host " - $jsonPath"
Write-Host " - $mdPath"
