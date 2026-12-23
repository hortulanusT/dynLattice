// rod A of test 3a, and a short rod far to the side whose nodes are the plate at y = 0
Point(1) = { 0, -1.06, 0, 0.1 };
Point(2) = { 0, -0.06, 0, 0.1 };
Point(3) = { 2, 0, 0, 0.1 };
Point(4) = { 2.2, 0, 0, 0.1 };
Line(1) = { 1, 2 };
Line(2) = { 3, 4 };
