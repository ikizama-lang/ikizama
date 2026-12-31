Here it is:

```ikizama
export fun fizzbuzz(count : int) : list<string> {
    const lines : list<string> = [];

    for (n in range(1, count + 1)) {
        if (n % 15 == 0) {
            lines.push("FizzBuzz");
        }
        elif (n % 3 == 0) {
            lines.push("Fizz");
        }
        elif (n % 5 == 0) {
            lines.push("Buzz");
        }
        else {
            lines.push(n.toString());
        }
    }

    return lines;
}
```
