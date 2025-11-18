# Video scan test script

$loginBody = @{
    username = "admin"
    password = "admin123"
} | ConvertTo-Json

$loginResponse = Invoke-RestMethod -Uri "http://localhost:8080/api/login" -Method Post -Body $loginBody -ContentType "application/json"

if ($loginResponse.success) {
    $token = $loginResponse.token
    Write-Host "Login successful! Token: $($token.Substring(0, 20))..." -ForegroundColor Green

    Write-Host "Scanning video folder..." -ForegroundColor Cyan

    $headers = @{
        "Authorization" = "Bearer $token"
        "Content-Type" = "application/json"
    }

    try {
        $scanResponse = Invoke-RestMethod -Uri "http://localhost:8080/api/admin/videos/scan" -Method Post -Headers $headers -TimeoutSec 120

        Write-Host "Scan completed!" -ForegroundColor Green
        Write-Host "New videos: $($scanResponse.new_videos)" -ForegroundColor Yellow
        Write-Host "Message: $($scanResponse.message)" -ForegroundColor White
    } catch {
        Write-Host "Scan failed!" -ForegroundColor Red
        Write-Host "Error: $_" -ForegroundColor Red
    }
} else {
    Write-Host "Login failed!" -ForegroundColor Red
    Write-Host $loginResponse.message -ForegroundColor Red
}
