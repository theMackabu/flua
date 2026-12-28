# Development workloads

This table compares FLua 0.3-dev with FTLC `b94f24d`, FLua 0.2 with FTLC `6a31d6f`
and Lua 5.5.1 on an Apple M5 Pro. See the [method](method.md) before comparing a new run.

The median build time across the 36 cases was 15.67 ms. Twenty-one measured inputs took a direct path,
including one conditional executable. The remaining 15 used a Lua state. The median build times for
those two groups were 14.38 ms and 58.20 ms respectively.

All time columns are in milliseconds. Build is for FLua 0.3-dev. The two ratios divide the comparison
time by FLua 0.3-dev launch time. Values above one favor FLua. The main table uses no profile data.

| Program | Path | Build | Old FLua | FLua | Lua | vs old | vs Lua |
|---|---|---:|---:|---:|---:|---:|---:|
| bytes | direct | 40.38 | 60.35 | 4.97 | 42.75 | 12.15× | 8.61× |
| closure | runtime | 58.86 | 25.48 | 3.30 | 14.95 | 7.71× | 4.52× |
| feedback | runtime | 57.69 | 21.48 | 4.08 | 12.27 | 5.27× | 3.01× |
| fields | direct | 13.77 | 66.74 | 5.27 | 31.67 | 12.66× | 6.01× |
| filter | direct | 14.87 | 16.93 | 4.21 | 10.29 | 4.02× | 2.44× |
| frequency | direct | 16.19 | 14.58 | 4.63 | 14.91 | 3.15× | 3.22× |
| inherited | runtime | 58.63 | 23.25 | 9.90 | 15.59 | 2.35× | 1.57× |
| ipairs | runtime | 58.39 | 23.40 | 3.44 | 17.77 | 6.80× | 5.16× |
| keyvalues | direct | 14.51 | 16.81 | 3.90 | 17.65 | 4.31× | 4.53× |
| lifecycle | runtime | 58.52 | 10.62 | 10.09 | 19.72 | 1.05× | 1.95× |
| loops | direct | 15.15 | 51.61 | 6.49 | 26.02 | 7.95× | 4.01× |
| math | runtime | 58.52 | 36.37 | 3.90 | 22.85 | 9.31× | 5.85× |
| packet | runtime | 59.05 | 26.40 | 16.39 | 17.45 | 1.61× | 1.06× |
| records | direct | 13.21 | 30.32 | 3.34 | 25.70 | 9.08× | 7.70× |
| reduce | direct | 13.70 | 77.75 | 5.46 | 34.74 | 14.23× | 6.36× |
| replace | direct | 14.70 | 12.96 | 4.00 | 16.02 | 3.24× | 4.00× |
| replacements | direct | 13.90 | 38.02 | 3.23 | 31.24 | 11.78× | 9.68× |
| rows | direct | 17.49 | 24.10 | 5.08 | 20.77 | 4.75× | 4.09× |
| signature | runtime | 58.20 | 20.42 | 4.12 | 12.27 | 4.96× | 2.98× |
| stencil | direct | 14.70 | 82.97 | 4.70 | 41.24 | 17.67× | 8.78× |
| unicode | direct | 14.77 | 10.29 | 4.14 | 9.73 | 2.49× | 2.35× |
| vectors | direct | 13.63 | 29.62 | 3.11 | 24.95 | 9.53× | 8.03× |
| words | direct | 14.38 | 21.65 | 3.96 | 20.31 | 5.47× | 5.13× |
| generator | direct | 12.91 | 31.12 | 3.13 | 192.89 | 9.94× | 61.58× |
| resume | direct | 13.45 | 40.69 | 3.37 | 198.24 | 12.08× | 58.86× |
| choose | direct | 12.27 | 25.55 | 3.53 | 15.49 | 7.23× | 4.39× |
| sieve | direct | 14.23 | 15.49 | 3.69 | 11.58 | 4.20× | 3.14× |
| sort | direct | 14.17 | 25.32 | 7.15 | 20.06 | 3.54× | 2.81× |
| particles | direct | 14.90 | 35.49 | 3.54 | 22.49 | 10.03× | 6.36× |
| profiled | runtime | 58.05 | 21.10 | 21.20 | 11.92 | 1.00× | 0.56× |
| promoted | runtime | 58.42 | 21.25 | 4.25 | 11.27 | 5.01× | 2.65× |
| kernel | runtime | 42.02 | 3.87 | 3.73 | 9.31 | 1.04× | 2.50× |
| add | runtime | 42.13 | 31.17 | 3.35 | 15.45 | 9.29× | 4.61× |
| affine | runtime | 41.97 | 31.83 | 3.43 | 16.43 | 9.28× | 4.79× |
| dot | runtime | 41.97 | 43.18 | 3.13 | 30.86 | 13.82× | 9.87× |
| pair | runtime | 43.61 | 32.83 | 3.89 | 21.26 | 8.44× | 5.47× |

## Training on a numeric signature

In [feedback.lua](../../tools/workloads/feedback.lua), changing the second factor to an integer still
allows the `fnni` guard. Lua has already computed a floating-point result on the left. That `promoted`
run took 4.25 ms. Changing the first factor to an integer can change overflow behavior. This
`profiled` case took 21.20 ms without feedback and 4.25 ms after training on the same input. The
trained build used the observed `iffi` signature.

A separate run trained on `2000000 2 2.5 7.0` and tested `1200000 -9 0.125 3.0`. The loop count and
all factors changed, while the type signature stayed the same. The median fell from 14.77 ms to 3.89
ms. Lua took 8.62 ms. The trained and untrained programs also matched the interpreter on input
containing the largest signed 64-bit integer and on two other numeric signatures.

[Raw timings](../timings.json) · [Upstream scripts](lua.md) · [Measurements](../performance.md) · [Engineering index](../index.md)
