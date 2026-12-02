// Lists, maps and the standard library.
let xs = [3, 1, 2];
push(xs, 10);
print xs;
print len(xs);

let m = { name: "miniscript", answer: 41 };
m.version = "0.3";
print keys(m);
print m.name + " " + m.version;
print m["answer"] + 1;
print str(12) + "!";
print num("40") + 2;
print m.missing;
