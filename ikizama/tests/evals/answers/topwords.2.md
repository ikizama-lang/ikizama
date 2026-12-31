```ikizama
export fun topWords(text : string, count : int) : list<(string, int)> {
    const counts : map<string, int> = {};
    var word = "";

    for (c in (text.toLower() + " ").characters()) {
        if (c >= "a" and c <= "z") {
            word += c;
        }
        elif (word != "") {
            counts[word] = counts.get(word, 0) + 1;
            word = "";
        }
    }

    const words = counts.items();
    words.sort((a, b) => if (a.1 != b.1) b.1 - a.1 elif (a.0 < b.0) -1 else 1);
    return words.take(count);
}
```
