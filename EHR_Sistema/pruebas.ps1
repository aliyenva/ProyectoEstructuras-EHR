# pruebas.ps1  –  Compila y ejecuta las pruebas unitarias (MinGW / MSYS2 ucrt64)
# Uso: .\pruebas.ps1
# Código de salida: 0 si todas pasan, distinto de 0 si alguna falla.

$GPP = "C:\msys64\ucrt64\bin\g++.exe"
if (-not (Test-Path $GPP)) { $GPP = "g++" }   # en CI g++ está en el PATH

if (-not (Test-Path "build")) { New-Item -ItemType Directory -Path "build" | Out-Null }

Write-Host "`n  [Pruebas] Compilando tests\pruebas.cpp..." -ForegroundColor Cyan
& $GPP -std=c++17 -Wall -O2 -Iinclude tests\pruebas.cpp -o build\pruebas.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "  [Pruebas] ERROR de compilacion" -ForegroundColor Red
    exit 1
}

& .\build\pruebas.exe
$codigo = $LASTEXITCODE
if ($codigo -eq 0) { Write-Host "  [Pruebas] TODAS PASARON" -ForegroundColor Green }
else               { Write-Host "  [Pruebas] HAY FALLOS (codigo $codigo)" -ForegroundColor Red }
exit $codigo
