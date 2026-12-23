function Add-FxNode([string]$Class,[int]$X,[int]$Y) {
    $prefix="MaterialExpression$Class"
    $old=@($graph | Where-Object { $_.refPath -like "*:$($prefix)_*" -and !$seen.ContainsKey($_.refPath) } |
        Sort-Object {[int]$_.refPath.Split('_')[-1]})
    if($old.Count){ $node=$old[0] }
    elseif ($update) {
        $node=Invoke-FxOperation $materials AddExpression @{materialOrFunction=$master;expressionClass=@{refPath="/Script/Engine.$prefix"};x=$X;y=$Y}
    } else {throw "Missing node $prefix on $name"}
    if (!$node.refPath){throw "Not an expression $Class"}
    $seen[$node.refPath]=$true
    $node
}
function Connect-FxNodes($Source, [string]$Output, $Dest, [string]$Pin) {
    if ((Invoke-FxOperation $materials ConnectExpressions @{fromExpression=$Source;fromOutputName=$Output;
          toExpression=$Dest;toInputName=$Pin}) -eq $false) { throw "Failed to connect $($Source.refPath) to $Pin" }
}
function Set-FxOutput($Expression,[string]$Property) {
    if ($update -and ((Invoke-FxOperation $materials ConnectToOutput @{expression=$Expression;outputName='';materialProperty=$Property}) -eq $false)) {
        throw "Material output $Property"
    }
    $result=Invoke-FxOperation $materials GetPropertyInput @{material=$master;materialProperty=$Property}
    if (($result|ConvertTo-Json -Compress -Depth 20) -notlike "*$($Expression.refPath)*") {
        throw "Missing $Property connection on $name"
    }
}
function Set-FxShader($Node,$File,[string]$Type,$Channels) {
    $shader=(Get-Content -LiteralPath $File -Raw -Encoding utf8).Replace("`r`n","`n").Trim()
    # Embed local shader code in the saved Custom node so packaged games have no loose includes.
    if ($shader.Contains('#include "Readability.ush"')) {
        $grade=(Get-Content -LiteralPath "$PSScriptRoot/Readability.ush" -Raw -Encoding utf8).Replace("`r`n","`n").Trim()
        if (!$grade) {throw 'Missing VFX response'}
        $shader=$shader.Replace('#include "Readability.ush"',$grade)
    }
    if (!$shader) { throw "Empty shader $File" }
    $old=Get-FxProperties $Node @('Inputs','OutputType','Code')
    $pins=@($Channels.Keys)
    if($update) {
        $fields=@{Code=$shader;OutputType=$Type;Description=[IO.Path]::GetFileNameWithoutExtension($File)}
        if (($old.Inputs.inputName -join '|') -cne ($pins -join '|')) {
            if($old.Inputs.Count) {Set-FxProperties $Node @{Inputs=@()}}
            $fields.Inputs=@($pins | ForEach-Object {@{inputName=$_}})
        }
        Set-FxProperties $Node $fields
        foreach($pin in $pins) {
            $outPin=if ($Channels[$pin].refPath -match 'MaterialExpression(VectorParameter|ParticleColor)_') {'RGBA'} else {''}
            Connect-FxNodes $Channels[$pin] $outPin $Node $pin
        }
        $old=Get-FxProperties $Node @('Inputs','OutputType','Code')
    }
    if($old.Code.Replace("`r`n","`n").Trim() -cne $shader -or $old.OutputType -cne $Type -or
       ($old.Inputs.inputName -join '|') -cne ($pins -join '|')) {throw "Stale $File on $name"}
    foreach($item in $old.Inputs) {
        if ($item.input.expression.refPath -cne $Channels[$item.inputName].refPath){throw "Unlinked input $($item.inputName) on $name"}
    }
}
