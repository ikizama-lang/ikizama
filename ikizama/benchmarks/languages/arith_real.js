function leibniz(n) {
    let sum = 0.0, sign = 1.0, denominator = 1.0, i = 0;
    while (i < n) { sum = sum + sign / denominator; sign = -sign; denominator = denominator + 2.0; i = i + 1; }
    return 4.0 * sum;
}
function oscillator(n) {
    let position = 1.0, velocity = 0.0, dt = 0.001, i = 0;
    while (i < n) {
        const force = -position * 4.0 - velocity * 0.1;
        velocity = velocity + force * dt;
        position = position + velocity * dt;
        i = i + 1;
    }
    return position;
}
console.log(leibniz(4000000).toFixed(9));
console.log(oscillator(2000000).toFixed(9));
