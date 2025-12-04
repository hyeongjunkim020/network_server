# JWT_SECRET 자동 생성 스크립트 (Windows PowerShell)
# 64자 이상의 암호학적으로 안전한 무작위 문자열을 생성합니다.

param(
    [string]$EnvFile = ".env"
)

$MinLength = 64

Write-Host "==========================================" -ForegroundColor Cyan
Write-Host "  JWT_SECRET 자동 생성 스크립트" -ForegroundColor Cyan
Write-Host "==========================================" -ForegroundColor Cyan

# .env 파일 존재 여부 확인
if (-not (Test-Path $EnvFile)) {
    Write-Host "[ERROR] .env 파일을 찾을 수 없습니다: $EnvFile" -ForegroundColor Red
    exit 1
}

# 현재 JWT_SECRET 추출
$envContent = Get-Content $EnvFile -Raw
$currentSecretMatch = [regex]::Match($envContent, "^JWT_SECRET=(.*)$", [System.Text.RegularExpressions.RegexOptions]::Multiline)
$currentSecret = if ($currentSecretMatch.Success) { $currentSecretMatch.Groups[1].Value.Trim() } else { "" }

if ([string]::IsNullOrEmpty($currentSecret)) {
    Write-Host "[INFO] JWT_SECRET이 설정되지 않았습니다. 새로 생성합니다." -ForegroundColor Yellow
}
elseif ($currentSecret.Length -lt $MinLength) {
    Write-Host "[WARN] 현재 JWT_SECRET이 너무 짧습니다 ($($currentSecret.Length)자 < $MinLength자)." -ForegroundColor Yellow
    Write-Host "[INFO] 더 안전한 시크릿을 생성합니다." -ForegroundColor Yellow
}
else {
    Write-Host "[OK] 현재 JWT_SECRET이 이미 충분히 길습니다 ($($currentSecret.Length)자)." -ForegroundColor Green
    $confirm = Read-Host "그래도 새로운 시크릿을 생성하시겠습니까? (y/N)"
    if ($confirm -ne "y" -and $confirm -ne "Y") {
        Write-Host "취소되었습니다."
        exit 0
    }
}

# 새 JWT_SECRET 생성 (64자, URL-safe)
$bytes = New-Object byte[] 48
$rng = [System.Security.Cryptography.RandomNumberGenerator]::Create()
$rng.GetBytes($bytes)
$newSecret = [Convert]::ToBase64String($bytes).Replace('+', '-').Replace('/', '_').Substring(0, 64)

if ([string]::IsNullOrEmpty($newSecret) -or $newSecret.Length -lt $MinLength) {
    Write-Host "[ERROR] 시크릿 생성 실패." -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "[SUCCESS] 새 JWT_SECRET 생성 완료 ($($newSecret.Length)자)" -ForegroundColor Green
$displaySecret = $newSecret.Substring(0, 10) + "..." + $newSecret.Substring($newSecret.Length - 10)
Write-Host "새 시크릿: $displaySecret (보안상 일부만 표시)"

# 백업 생성
$timestamp = Get-Date -Format "yyyyMMdd_HHmmss"
$backupFile = "$EnvFile.backup.$timestamp"
Copy-Item $EnvFile $backupFile
Write-Host "[INFO] 백업 생성: $backupFile" -ForegroundColor Green

# .env 파일 업데이트
$envLines = Get-Content $EnvFile
$updated = $false
$newLines = @()

foreach ($line in $envLines) {
    if ($line -match "^JWT_SECRET=") {
        $newLines += "JWT_SECRET=$newSecret"
        $updated = $true
    }
    else {
        $newLines += $line
    }
}

if (-not $updated) {
    $newLines += "JWT_SECRET=$newSecret"
}

$newLines | Set-Content $EnvFile -Encoding UTF8

Write-Host "[SUCCESS] .env 파일이 업데이트되었습니다." -ForegroundColor Green
Write-Host ""
Write-Host "[IMPORTANT] 서버를 재시작하면 기존 JWT 토큰이 무효화됩니다." -ForegroundColor Yellow
Write-Host "[IMPORTANT] 모든 사용자가 다시 로그인해야 합니다." -ForegroundColor Yellow
Write-Host ""
