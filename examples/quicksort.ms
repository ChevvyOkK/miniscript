// Functional quicksort over lists.
fn quicksort(xs) {
    if len(xs) < 2 { return xs; }
    let pivot = xs[0];
    let less = [];
    let more = [];
    let i = 1;
    while i < len(xs) {
        if xs[i] < pivot { push(less, xs[i]); } else { push(more, xs[i]); }
        i = i + 1;
    }
    return quicksort(less) + [pivot] + quicksort(more);
}

print quicksort([5, 3, 8, 1, 9, 2, 7, 3]);
print quicksort([]);
print quicksort(["pear", "apple", "fig"]);
