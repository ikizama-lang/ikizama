<?php
function leibniz($n) {
    $sum = 0.0; $sign = 1.0; $denominator = 1.0; $i = 0;
    while ($i < $n) {
        $sum = $sum + $sign / $denominator;
        $sign = -$sign;
        $denominator = $denominator + 2.0;
        $i = $i + 1;
    }
    return 4.0 * $sum;
}
function oscillator($n) {
    $position = 1.0; $velocity = 0.0; $dt = 0.001; $i = 0;
    while ($i < $n) {
        $force = -$position * 4.0 - $velocity * 0.1;
        $velocity = $velocity + $force * $dt;
        $position = $position + $velocity * $dt;
        $i = $i + 1;
    }
    return $position;
}
printf("%.9f\n", leibniz(4000000));
printf("%.9f\n", oscillator(2000000));
