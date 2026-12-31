function concatenating(n) {
    let total = 0, i = 0;
    while (i < n) { const text = "テスト文字列 " + i; total = total + text.length; i = i + 1; }
    return total;
}
function interpolating(n) {
    let total = 0, i = 0;
    while (i < n) { const text = `item ${i} of ${n}: ${i * 2}`; if (text.includes("99")) total = total + 1; i = i + 1; }
    return total;
}
console.log(concatenating(2000000));
console.log(interpolating(1000000));
