#include <math.h>
double flua_float_div(double a, double b) {
  return floor(a / b);
}
double flua_float_mod(double a, double b) {
  double r = fmod(a, b);
  return (r > 0 ? b < 0 : r < 0 && b > 0) ? r + b : r;
}
double flua_float_pow(double a, double b) {
  return b == 2 ? a * a : pow(a, b);
}

int flua_compare_if(long long a, double b) {
  if (b != b) return 2;
  if (b >= 0x1p63) return -1;
  if (b < -0x1p63) return 1;
  long long n = (long long)b;
  if (a != n) return a < n ? -1 : 1;
  return (double)n < b ? -1 : (double)n > b;
}

long long flua_forlimit(double v, int positive) {
  if (v >= 0x1p63) return 0x7fffffffffffffffLL;
  if (!(v >= -0x1p63)) return -0x7fffffffffffffffLL - 1;
  return (long long)(positive ? floor(v) : ceil(v));
}

double flua_math_sin(double x) {
  return sin(x);
}
double flua_math_cos(double x) {
  return cos(x);
}
double flua_math_tan(double x) {
  return tan(x);
}
double flua_math_asin(double x) {
  return asin(x);
}
double flua_math_acos(double x) {
  return acos(x);
}
double flua_math_atan(double y, double x) {
  return atan2(y, x);
}
double flua_math_exp(double x) {
  return exp(x);
}
double flua_math_deg(double x) {
  return x * (180.0 / 3.14159265358979323846);
}
double flua_math_rad(double x) {
  return x * (3.14159265358979323846 / 180.0);
}
double flua_math_log(double x) {
  return log(x);
}
double flua_math_logbase(double x, double base) {
  if (base == 2) return log2(x);
  if (base == 10) return log10(x);
  return log(x) / log(base);
}
double flua_math_fmod(double x, double y) {
  return fmod(x, y);
}
long long flua_math_irem(long long x, long long y) {
  return y == -1 ? 0 : x % y;
}

long long flua_int_mod(long long a, long long b) {
  if (b == -1) return 0;
  long long r = a % b;
  return (r && ((r < 0) != (b < 0))) ? r + b : r;
}
long long flua_int_div(long long a, long long b) {
  if (b == -1) return (long long)(0ULL - (unsigned long long)a);
  return a / b - (a % b != 0 && ((a < 0) != (b < 0)));
}
