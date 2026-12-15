param(
    [string]$PgDsn = $env:PG_DSN
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
    $env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH

    Write-Host "[1/3] Compiling custom DB vs SQLite benchmark (-std=c++20 -O2)..."
    & "C:\msys64\ucrt64\bin\c++.exe" -std=c++20 -O2 -Wall -Wextra `
        -Iinclude -IC:/msys64/ucrt64/include `
        foreign-DB/bench_db_vs_sqlite.cpp `
        src/storage/disk_manager.cpp `
        src/storage/bitmap_page.cpp `
        src/buffer/lru_replacer.cpp `
        src/buffer/buffer_pool_manager.cpp `
        src/buffer/page_guard.cpp `
        -LC:/msys64/ucrt64/lib -lsqlite3 `
        -o foreign-DB/bench_db_vs_sqlite.exe
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation of bench_db_vs_sqlite.cpp failed with exit code $LASTEXITCODE"
    }

    Write-Host "[2/3] Running custom DB vs SQLite benchmark..."
    & ".\foreign-DB\bench_db_vs_sqlite.exe"

    Write-Host "`n[3/3] Checking PostgreSQL benchmark..."
    if ($PgDsn) {
        python foreign-DB/bench_postgres.py --dsn $PgDsn
    } else {
        Write-Host "PostgreSQL skipped: no DSN provided (set PG_DSN or pass -PgDsn)."
    }
}
finally {
    Pop-Location
}
