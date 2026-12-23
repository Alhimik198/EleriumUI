param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("EdgeUI_Modern", "Untarnished_Minimal", "NordicUI_Runic", "DearDiary_Ink", "SkyUI_Classic", "VanillaVector")]
    [string]$Pack
)

$ErrorActionPreference = "Stop"
$packsRoot = $PSScriptRoot
$iconsDir = [System.IO.Path]::GetFullPath((Join-Path $packsRoot "..\Icons"))
$keys = @("health", "magicka", "stamina", "sword", "dagger", "axe", "mace", "greatsword", "battleaxe", "bow", "crossbow", "staff", "fist", "shield", "torch", "ammo", "magic_fire", "magic_frost", "magic_shock", "magic_restore", "magic_alteration", "magic_conjuration", "magic_illusion", "magic_ward", "shout", "power", "potion", "poison", "food", "armor", "gold", "carry", "clock", "stealth", "boss", "oxygen", "hunger", "cold", "fatigue", "thirst", "warmth", "buff", "debuff", "xp", "loot", "companion", "summon")

if (-not (Test-Path -LiteralPath $iconsDir)) {
    New-Item -ItemType Directory -Path $iconsDir -Force | Out-Null
}

foreach ($k in $keys) {
    foreach ($ext in @(".png", ".dds")) {
        $target = Join-Path $iconsDir ($k + $ext)
        if (Test-Path -LiteralPath $target) {
            Remove-Item -LiteralPath $target -Force
        }
    }
}

if ($Pack -eq "VanillaVector") {
    Write-Host "Restored built-in vector icons (removed 47 category PNGs; compass_sets kept intact)."
    exit 0
}

$srcDir = Join-Path $packsRoot $Pack
if (-not (Test-Path -LiteralPath $srcDir)) {
    throw "Pack folder not found: $srcDir"
}

$copied = 0
foreach ($k in $keys) {
    $srcFile = Join-Path $srcDir ($k + ".png")
    if (Test-Path -LiteralPath $srcFile) {
        Copy-Item -LiteralPath $srcFile -Destination (Join-Path $iconsDir ($k + ".png")) -Force
        $copied++
    }
}

Write-Host "Activated '$Pack' ($copied icons) -> $iconsDir. Restart game or reload EleriumUI textures to apply."
