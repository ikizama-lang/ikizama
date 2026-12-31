function maps(n) {
    const squares = new Map(); let i = 0;
    while (i < n) { squares.set(i, i * i % 1000); i = i + 1; }
    let total = 0; i = 0;
    while (i < n) { total = total + squares.get(i * 7 % n); i = i + 1; }
    return total;
}
function lists(n) {
    const values = []; let i = 0;
    while (i < n) { values.push(i * 7919 % n); i = i + 1; }
    let total = 0; i = 0;
    while (i < n) { total = (total + values[i] * i) % 1000003; i = i + 1; }
    values.sort((a, b) => a - b);
    return total + values[Math.floor(n / 2)];
}
console.log(maps(500000));
console.log(lists(1000000));
