# A huge block is in source order for size too: the time of the ILP scheduler,
# which size otherwise uses, grows with the square of the block (20 seconds for
# 25000 instructions). In source order the xor comes before the store# the ILP
# scheduler puts the store first.
# RUN: %python %s 20 | llc -mtriple=pi32v2 | FileCheck %s --check-prefix=ILP
# RUN: %python %s 3000 | llc -mtriple=pi32v2 | FileCheck %s --check-prefix=SOURCE
# ILP:         r3 *= r2
# ILP-NEXT:    [r1+0] = r2
# ILP-NEXT:    r3 ^= r2
# SOURCE:      r3 *= r2
# SOURCE-NEXT: r3 ^= r2
# SOURCE-NEXT: [r1+0] = r2

import sys

n = int(sys.argv[1])
print("define i32 @f(ptr %p, ptr %q, i32 %x) optsize {")
print("  %s0 = add i32 %x, 0")
for i in range(n):
    print(f"  %a{i} = getelementptr i32, ptr %p, i32 {i}")
    print(f"  %v{i} = load volatile i32, ptr %a{i}")
    print(f"  %m{i} = mul i32 %v{i}, %x")
    print(f"  %s{i + 1} = xor i32 %s{i}, %m{i}")
    print(f"  store volatile i32 %s{i}, ptr %q")
print(f"  ret i32 %s{n}")
print("}")
