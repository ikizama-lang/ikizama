<?php
function naturals($n) {
    $i = 0;
    while ($i < $n) { yield $i; $i = $i + 1; }
}
function filtered($predicate, $values) {
    foreach ($values as $x) { if ($predicate($x)) yield $x; }
}
function summing($n) {
    $total = 0;
    foreach (naturals($n) as $x) $total = $total + $x % 3;
    return $total;
}
function filtering($n) {
    $total = 0;
    foreach (filtered(fn($x) => $x % 5 == 0, naturals($n)) as $x) $total = $total + $x % 7;
    return $total;
}
echo summing(2000000), "\n";
echo filtering(1000000), "\n";
