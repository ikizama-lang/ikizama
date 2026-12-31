<?php
function concatenating($n) {
    $total = 0; $i = 0;
    while ($i < $n) {
        $text = "テスト文字列 " . $i;
        $total = $total + mb_strlen($text);
        $i = $i + 1;
    }
    return $total;
}
function interpolating($n) {
    $total = 0; $i = 0;
    while ($i < $n) {
        $text = "item $i of $n: " . ($i * 2);
        if (str_contains($text, "99")) $total = $total + 1;
        $i = $i + 1;
    }
    return $total;
}
echo concatenating(2000000), "\n";
echo interpolating(1000000), "\n";
