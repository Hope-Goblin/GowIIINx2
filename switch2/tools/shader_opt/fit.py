#!/usr/bin/env python3
"""The polynomial of gow3_glsl_opt.cpp's gow3_dg: x * (a1 + a2 x + ...) nearest to the sRGB decode, by the largest difference as seen
on the screen (encoded again, in 255ths), with 1 -> 1 exactly. pip install numpy scipy"""
import numpy as np
from scipy.optimize import linprog
x = np.linspace(0, 1, 4001)[1:]
f = np.where(x > 0.04045, ((x + 0.055) / 1.055) ** 2.4, x / 12.92)
slope = np.where(x > 0.04045, 2.4 / 1.055 * ((x + 0.055) / 1.055) ** 1.4, 1 / 12.92)
encode = lambda y: np.where(y > 0.0031308, 1.055 * np.maximum(y, 1e-9) ** (1 / 2.4) - 0.055, 12.92 * y)
for n in (5, 6, 7, 8):
    A, b = np.stack([x ** k for k in range(1, n + 1)], 1) / slope[:, None], f / slope
    e = -np.ones((len(x), 1))
    r = linprog(np.r_[np.zeros(n), 1], A_ub=np.vstack([np.hstack([A, e]), np.hstack([-A, e])]), b_ub=np.r_[b, -b],
                A_eq=np.r_[np.ones(n), 0][None], b_eq=[1], bounds=[(None, None)] * n + [(0, None)], method='highs')
    p = r.x[:-1].astype('f4')
    y = sum(p[k] * x ** (k + 1) for k in range(n))
    print(n, 'terms, worst %.3f/255, rising %s:' % (np.abs(encode(y) - x).max() * 255, bool((np.diff(y) > 0).all())), [float('%.10g' % v) for v in p])
