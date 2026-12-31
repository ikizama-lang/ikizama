<?php
function count_to($n) {
    $i = 0;
    while ($i < $n) $i = $i + 1;
    return $i;
}
echo count_to(20000000), "\n";
