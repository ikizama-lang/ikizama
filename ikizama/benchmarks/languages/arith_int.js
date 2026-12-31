// x * 1103515245 overflows the 53 bits of a double: Math.imul keeps the low 32 bits, enough for the modulo 2^31.
function mix(n) {
    let hash = 0, x = 12345, i = 0;
    while (i < n) {
        x = (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
        hash = (hash ^ (x >> 3)) & 16777215;
        hash = hash + i % 7;
        i = i + 1;
    }
    return hash;
}
console.log(mix(5000000));
