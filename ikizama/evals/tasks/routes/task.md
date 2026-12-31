kind: write
level: 3

A directed graph is a `map<string, list<(string, int)>>`: from each node, the nodes that it reaches with the length of the road,
never negative. A node without roads may not be a key. Write
`shortest(graph : map<string, list<(string, int)>>, from : string, to : string) : (int, list<string>)?`: the length of the shortest
path and its nodes, both ends included, or none when there is no path. From a node to itself the length is 0. It must be fast
on thousands of nodes: use a heap.
