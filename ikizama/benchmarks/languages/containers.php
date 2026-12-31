<?php
function maps($n) {
    $squares = [];
    $i = 0;
    while ($i < $n) { $squares[$i] = $i * $i % 1000; $i = $i + 1; }
    $total = 0; $i = 0;
    while ($i < $n) { $total = $total + $squares[$i * 7 % $n]; $i = $i + 1; }
    return $total;
}
function lists($n) {
    $values = [];
    $i = 0;
    while ($i < $n) { $values[] = $i * 7919 % $n; $i = $i + 1; }
    $total = 0; $i = 0;
    while ($i < $n) { $total = ($total + $values[$i] * $i) % 1000003; $i = $i + 1; }
    sort($values);
    return $total + $values[intdiv($n, 2)];
}
echo maps(500000), "\n";
echo lists(1000000), "\n";
