<?php
function make_counter($step) {
    $count = 0;
    return function () use (&$count, $step) {
        $count = $count + $step;
        return $count;
    };
}
function apply($f, $value) { return $f($value); }
function counting($n) {
    $next = make_counter(3); $last = 0; $i = 0;
    while ($i < $n) { $last = $next(); $i = $i + 1; }
    return $last;
}
function applying($n) {
    $offset = 7;
    $add = fn($x) => $x + $offset;
    $total = 0; $i = 0;
    while ($i < $n) { $total = apply($add, $total) % 1000003; $i = $i + 1; }
    return $total;
}
echo counting(3000000), "\n";
echo applying(2000000), "\n";
