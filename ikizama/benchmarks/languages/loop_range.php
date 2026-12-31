<?php
function sum_to($n) {
    $total = 0;
    for ($i = 0; $i < $n; $i++) $total = $total + $i;
    return $total;
}
echo sum_to(20000000), "\n";
