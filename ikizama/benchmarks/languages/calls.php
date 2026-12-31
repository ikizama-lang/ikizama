<?php
function fibonacci($n) {
    if ($n < 2) return $n;
    return fibonacci($n - 1) + fibonacci($n - 2);
}
function clamp($value, $low, $high) {
    if ($value < $low) return $low;
    if ($value > $high) return $high;
    return $value;
}
function clamped($n) {
    $total = 0; $i = 0;
    while ($i < $n) {
        $total = $total + clamp($i % 100, 10, 90);
        $i = $i + 1;
    }
    return $total;
}
echo fibonacci(30), "\n";
echo clamped(2000000), "\n";
