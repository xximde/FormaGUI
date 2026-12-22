/*
 * Канонический цвет FormaGUI — единственная реализация цветовой математики
 * (R03, RD-02/RD-06).
 *
 * Внутренняя арифметика — double (та же, что в проверенном референсе
 * color_ref.c / verify_golden.py); хранение — float32 (канон RGBA32F).
 * Константы переносятся бит-в-бит из референса; их изменение ловится
 * golden-тестами.
 */
#include <forma/forma_color.h>

#include <float.h>
#include <math.h>

#include "core/color/forma_color_internal.h"

FORMA_EXTERN_C_BEGIN

#define FORMA_COLOR_PI 3.14159265358979323846

/* ---------------- sRGB transfer (IEC 61966-2-1, точная кусочная) ---------------- */

static double color_srgb_decode_c(double c) {
	if (c <= 0.04045) return c / 12.92;
	return pow((c + 0.055) / 1.055, 2.4);
}

static double color_srgb_encode_c(double c) {
	if (c <= 0.0031308) return 12.92 * c;
	return 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

/* Encode на границе представления: кламп [0, 1], затем u8 (round-half-away). */
static uint8_t color_srgb_encode_u8_c(double c) {
	double e;
	if (!(c > 0.0)) return 0; /* NaN и <= 0 */
	if (c >= 1.0) return 255;
	e = color_srgb_encode_c(c) * 255.0;
	if (e >= 254.5) return 255;
	return (uint8_t)lround(e);
}

/* Альфа линейна (гамма-кодированию не подвергается никогда):
 * на u8-границе — кламп [0,1] и lround(a*255). */
static uint8_t color_alpha_u8_c(double a) {
	if (!(a > 0.0)) return 0; /* NaN и <= 0 */
	if (a >= 1.0) return 255;
	return (uint8_t)lround(a * 255.0);
}

/* ---------------- XYZ (sRGB primaries, D65; Lindbloom-2007 матрица) ---------------- */

static void color_lin_srgb_to_xyz_c(double r, double g, double b, double *x, double *y, double *z) {
	*x = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
	*y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
	*z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
}

static void color_xyz_to_lin_srgb_c(double x, double y, double z, double *r, double *g, double *b) {
	*r = 3.2404542 * x - 1.5371385 * y - 0.4985314 * z;
	*g = -0.9692660 * x + 1.8760108 * y + 0.0415560 * z;
	*b = 0.0556434 * x - 0.2040259 * y + 1.0572252 * z;
}

/* ---------------- Display P3 (D65, TRC sRGB) ---------------- */

static void color_lin_p3_to_xyz_c(double r, double g, double b, double *x, double *y, double *z) {
	*x = 0.4865709486482 * r + 0.2656676931701 * g + 0.1982172852386 * b;
	*y = 0.2289745640690 * r + 0.6917385218365 * g + 0.0792869140935 * b;
	*z = 0.0000000000000 * r + 0.0451133818589 * g + 1.0439443689009 * b;
}

/* Точная инверсия lin_p3_to_xyz (inv*M=I до 1e-12); циркулируемая матрица
 * инверсией не является — см. R03 REPORT.md §11.2. */
static void color_xyz_to_lin_p3_c(double x, double y, double z, double *r, double *g, double *b) {
	*r = 2.4934969119415 * x - 0.9313836179221 * y - 0.4027107844609 * z;
	*g = -0.8294889695589 * x + 1.7626640603183 * y + 0.0236246858452 * z;
	*b = 0.0358458302437 * x - 0.0761723892680 * y + 0.9568845240076 * z;
}

/* ---------------- CIELAB / CIELCh (D65) ---------------- */

static double color_labf_c(double t) {
	const double d = 6.0 / 29.0;
	if (t > d * d * d) return cbrt(t);
	return t / (3.0 * d * d) + 4.0 / 29.0;
}

static double color_labfinv_c(double t) {
	const double d = 6.0 / 29.0;
	if (t > d) return t * t * t;
	return 3.0 * d * d * (t - 4.0 / 29.0);
}

static void color_lin_to_lab_c(double r, double g, double b, FormaLab *out) {
	double x, y, z, fx, fy, fz;
	const double xn = 0.95047, yn = 1.0, zn = 1.08883;
	color_lin_srgb_to_xyz_c(r, g, b, &x, &y, &z);
	fx = color_labf_c(x / xn);
	fy = color_labf_c(y / yn);
	fz = color_labf_c(z / zn);
	out->l = (float)(116.0 * fy - 16.0);
	out->a = (float)(500.0 * (fx - fy));
	out->b = (float)(200.0 * (fy - fz));
}

static void color_lab_to_lin_c(double l, double a, double b, double *r, double *g, double *bl) {
	double fy = (l + 16.0) / 116.0;
	double fx = fy + a / 500.0;
	double fz = fy - b / 200.0;
	color_xyz_to_lin_srgb_c(color_labfinv_c(fx) * 0.95047, color_labfinv_c(fy) * 1.0, color_labfinv_c(fz) * 1.08883, r, g, bl);
}

/* ---------------- OKLab / OKLCh (Ottosson, public domain) ---------------- */

static void color_lin_to_oklab_c(double r, double g, double b, double *L, double *a, double *bb) {
	double l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b;
	double m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b;
	double s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b;
	double l_ = cbrt(l), m_ = cbrt(m), s_ = cbrt(s);
	*L = 0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_;
	*a = 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_;
	*bb = 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_;
}

static void color_oklab_to_lin_c(double L, double a, double b, double *r, double *g, double *bl) {
	double l_ = L + 0.3963377774 * a + 0.2158037573 * b;
	double m_ = L - 0.1055613458 * a - 0.0638541728 * b;
	double s_ = L - 0.0894841775 * a - 1.2914855480 * b;
	double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
	*r = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
	*g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
	*bl = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
}

/* ---------------- HSL / HSV / HWB (CSS Color 4, sRGB-кодированные) ---------------- */

static double color_hue_sector_c(double h, double *r, double *g, double *b) {
	double hp = fmod(fmod(h, 360.0) + 360.0, 360.0) / 60.0;
	double x = 1.0 - fabs(fmod(hp, 2.0) - 1.0);
	if (hp < 1.0) { *r = 1.0; *g = x; *b = 0.0; }
	else if (hp < 2.0) { *r = x; *g = 1.0; *b = 0.0; }
	else if (hp < 3.0) { *r = 0.0; *g = 1.0; *b = x; }
	else if (hp < 4.0) { *r = 0.0; *g = x; *b = 1.0; }
	else if (hp < 5.0) { *r = x; *g = 0.0; *b = 1.0; }
	else { *r = 1.0; *g = 0.0; *b = x; }
	return hp;
}

static double color_hue_from_rgb_c(double r, double g, double b, double d) {
	double h;
	if (d > 0.0) {
		if (r >= g && r >= b) h = 60.0 * fmod((g - b) / d, 6.0);
		else if (g >= r && g >= b) h = 60.0 * ((b - r) / d + 2.0);
		else h = 60.0 * ((r - g) / d + 4.0);
	} else h = 0.0;
	if (h < 0.0) h += 360.0;
	return h;
}

/* ---------------- внутренние проверки входов ---------------- */

static bool color_all_finite4_c(double a, double b, double c, double d) {
	return isfinite(a) && isfinite(b) && isfinite(c) && isfinite(d);
}

static double color_clamp01_c(double v) {
	if (v < 0.0) return 0.0;
	if (v > 1.0) return 1.0;
	return v;
}

static double color_norm_deg_c(double deg) {
	double h = fmod(fmod(deg, 360.0) + 360.0, 360.0);
	if (h >= 360.0) h -= 360.0;
	return h;
}

static FormaColor color_make_c(double r, double g, double b, double a) {
	FormaColor color;
	color.r = (float)r;
	color.g = (float)g;
	color.b = (float)b;
	color.a = (float)a;
	color.set = true;
	return color;
}

/* ---------------- конструкторы ---------------- */

FormaColor forma_color_linear_rgb(float r, float g, float b) {
	if (!color_all_finite4_c(r, g, b, 1.0)) return forma_color_unset();
	return color_make_c(r, g, b, 1.0);
}

FormaColor forma_color_linear_rgba(float r, float g, float b, float a) {
	if (!color_all_finite4_c(r, g, b, a)) return forma_color_unset();
	return color_make_c(r, g, b, a);
}

FormaColor forma_color_rgb(uint8_t r, uint8_t g, uint8_t b) {
	return color_make_c(
		color_srgb_decode_c((double)r / 255.0),
		color_srgb_decode_c((double)g / 255.0),
		color_srgb_decode_c((double)b / 255.0),
		1.0);
}

FormaColor forma_color_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	FormaColor color = forma_color_rgb(r, g, b);
	color.a = (double)a / 255.0;
	return color;
}

FormaColor forma_color_rgbf(float r, float g, float b) {
	if (!color_all_finite4_c(r, g, b, 1.0)) return forma_color_unset();
	return color_make_c(
		color_srgb_decode_c(color_clamp01_c(r)),
		color_srgb_decode_c(color_clamp01_c(g)),
		color_srgb_decode_c(color_clamp01_c(b)),
		1.0);
}

FormaColor forma_color_rgbaf(float r, float g, float b, float a) {
	if (!color_all_finite4_c(r, g, b, a)) return forma_color_unset();
	return color_make_c(
		color_srgb_decode_c(color_clamp01_c(r)),
		color_srgb_decode_c(color_clamp01_c(g)),
		color_srgb_decode_c(color_clamp01_c(b)),
		color_clamp01_c(a));
}

FormaColor forma_color_hex(const char *hex) {
	unsigned value = 0;
	int digits = 0;
	if (!hex || hex[0] != '#') return forma_color_unset();
	++hex;
	while (hex[digits] != '\0') {
		char c = hex[digits];
		unsigned digit;
		if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
		else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a') + 10u;
		else return forma_color_unset();
		if (digits >= 8) return forma_color_unset();
		value = (value << 4) | digit;
		++digits;
	}
	if (digits == 6) {
		return forma_color_rgb((uint8_t)((value >> 16) & 0xFFu), (uint8_t)((value >> 8) & 0xFFu), (uint8_t)(value & 0xFFu));
	}
	if (digits == 8) {
		return forma_color_rgba((uint8_t)((value >> 24) & 0xFFu), (uint8_t)((value >> 16) & 0xFFu), (uint8_t)((value >> 8) & 0xFFu), (uint8_t)(value & 0xFFu));
	}
	return forma_color_unset();
}

bool forma_color_format_hex(FormaColor color, char *out, size_t capacity) {
	static const char digits_lower[] = "0123456789abcdef";
	uint8_t r, g, b, a;
	size_t need;
	if (!out) return false;
	r = color_srgb_encode_u8_c(color.set ? (double)color.r : 0.0);
	g = color_srgb_encode_u8_c(color.set ? (double)color.g : 0.0);
	b = color_srgb_encode_u8_c(color.set ? (double)color.b : 0.0);
	a = color_alpha_u8_c(color.set ? (double)color.a : 0.0);
	need = (a == 255) ? 8u : 10u;
	if (capacity < need) return false;
	out[0] = '#';
	out[1] = digits_lower[r >> 4];
	out[2] = digits_lower[r & 0xF];
	out[3] = digits_lower[g >> 4];
	out[4] = digits_lower[g & 0xF];
	out[5] = digits_lower[b >> 4];
	out[6] = digits_lower[b & 0xF];
	if (need == 8u) {
		out[7] = '\0';
	} else {
		out[7] = digits_lower[a >> 4];
		out[8] = digits_lower[a & 0xF];
		out[9] = '\0';
	}
	return true;
}

FormaColor forma_color_hsl(float h_deg, float s, float l) {
	return forma_color_hsla(h_deg, s, l, 1.0f);
}

FormaColor forma_color_hsla(float h_deg, float s, float l, float a) {
	double h, hr, r0, g0, b0, m, c;
	if (!color_all_finite4_c(h_deg, s, l, a)) return forma_color_unset();
	h = color_norm_deg_c(h_deg);
	s = color_clamp01_c(s);
	l = color_clamp01_c(l);
	hr = color_hue_sector_c(h, &r0, &g0, &b0);
	(void)hr;
	c = (1.0 - fabs(2.0 * l - 1.0)) * s;
	m = l - s * fmin(l, 1.0 - l);
	return color_make_c(
		color_srgb_decode_c(color_clamp01_c(m + c * r0)),
		color_srgb_decode_c(color_clamp01_c(m + c * g0)),
		color_srgb_decode_c(color_clamp01_c(m + c * b0)),
		color_clamp01_c(a));
}

FormaColor forma_color_hsv(float h_deg, float s, float v) {
	return forma_color_hsva(h_deg, s, v, 1.0f);
}

FormaColor forma_color_hsva(float h_deg, float s, float v, float a) {
	double h, r0, g0, b0, c, m;
	if (!color_all_finite4_c(h_deg, s, v, a)) return forma_color_unset();
	h = color_norm_deg_c(h_deg);
	s = color_clamp01_c(s);
	v = color_clamp01_c(v);
	color_hue_sector_c(h, &r0, &g0, &b0);
	c = v * s;
	m = v - c;
	return color_make_c(
		color_srgb_decode_c(color_clamp01_c(m + c * r0)),
		color_srgb_decode_c(color_clamp01_c(m + c * g0)),
		color_srgb_decode_c(color_clamp01_c(m + c * b0)),
		color_clamp01_c(a));
}

FormaColor forma_color_hwb(float h_deg, float w, float b) {
	return forma_color_hwba(h_deg, w, b, 1.0f);
}

FormaColor forma_color_hwba(float h_deg, float w, float b, float a) {
	double h, r0, g0, b0, v;
	if (!color_all_finite4_c(h_deg, w, b, a)) return forma_color_unset();
	h = color_norm_deg_c(h_deg);
	w = color_clamp01_c(w);
	b = color_clamp01_c(b);
	color_hue_sector_c(h, &r0, &g0, &b0);
	if (w + b >= 1.0) {
		double grey = w / (w + b);
		r0 = g0 = b0 = grey;
	} else {
		r0 = r0 * (1.0 - w - b) + w;
		g0 = g0 * (1.0 - w - b) + w;
		b0 = b0 * (1.0 - w - b) + w;
	}
	(void)v;
	return color_make_c(
		color_srgb_decode_c(color_clamp01_c(r0)),
		color_srgb_decode_c(color_clamp01_c(g0)),
		color_srgb_decode_c(color_clamp01_c(b0)),
		color_clamp01_c(a));
}

FormaColor forma_color_xyz(float x, float y, float z, float a) {
	double r, g, b;
	if (!color_all_finite4_c(x, y, z, a)) return forma_color_unset();
	x = fmin(fmax(x, 0.0), 1.1);
	y = color_clamp01_c(y);
	z = fmin(fmax(z, 0.0), 1.1);
	color_xyz_to_lin_srgb_c(x, y, z, &r, &g, &b);
	return color_make_c(r, g, b, color_clamp01_c(a));
}

FormaColor forma_color_lab(float l, float a, float b, float alpha) {
	double r, g, bl;
	if (!color_all_finite4_c(l, a, b, alpha)) return forma_color_unset();
	l = fmin(fmax(l, 0.0), 100.0);
	color_lab_to_lin_c(l, a, b, &r, &g, &bl);
	return color_make_c(r, g, bl, color_clamp01_c(alpha));
}

FormaColor forma_color_lch(float l, float c, float h_deg, float a) {
	double hr;
	if (!color_all_finite4_c(l, c, h_deg, a)) return forma_color_unset();
	l = fmin(fmax(l, 0.0), 100.0);
	if (c < 0.0) c = 0.0;
	hr = color_norm_deg_c(h_deg) * FORMA_COLOR_PI / 180.0;
	return forma_color_lab((float)l, (float)(c * cos(hr)), (float)(c * sin(hr)), a);
}

FormaColor forma_color_oklab(float l, float a, float b, float alpha) {
	double r, g, bl;
	if (!color_all_finite4_c(l, a, b, alpha)) return forma_color_unset();
	l = color_clamp01_c(l);
	color_oklab_to_lin_c(l, a, b, &r, &g, &bl);
	return color_make_c(r, g, bl, color_clamp01_c(alpha));
}

FormaColor forma_color_oklch(float l, float c, float h_deg, float a) {
	double hr;
	if (!color_all_finite4_c(l, c, h_deg, a)) return forma_color_unset();
	l = color_clamp01_c(l);
	if (c < 0.0) c = 0.0;
	hr = color_norm_deg_c(h_deg) * FORMA_COLOR_PI / 180.0;
	return forma_color_oklab((float)l, (float)(c * cos(hr)), (float)(c * sin(hr)), a);
}

FormaColor forma_color_display_p3(float r, float g, float b) {
	return forma_color_display_p3a(r, g, b, 1.0f);
}

FormaColor forma_color_display_p3a(float r, float g, float b, float a) {
	double x, y, z, lr, lg, lb;
	if (!color_all_finite4_c(r, g, b, a)) return forma_color_unset();
	r = color_clamp01_c(r);
	g = color_clamp01_c(g);
	b = color_clamp01_c(b);
	lr = color_srgb_decode_c(r);
	lg = color_srgb_decode_c(g);
	lb = color_srgb_decode_c(b);
	color_lin_p3_to_xyz_c(lr, lg, lb, &x, &y, &z);
	color_xyz_to_lin_srgb_c(x, y, z, &lr, &lg, &lb);
	return color_make_c(lr, lg, lb, color_clamp01_c(a));
}

/* ---------------- декомпозиции ---------------- */

FormaLinearRGB forma_color_to_linear(FormaColor color) {
	FormaLinearRGB out = {0.0f, 0.0f, 0.0f};
	if (!color.set) return out;
	out.r = color.r;
	out.g = color.g;
	out.b = color.b;
	return out;
}

FormaXYZ forma_color_to_xyz(FormaColor color) {
	FormaXYZ out = {0.0f, 0.0f, 0.0f};
	double x, y, z;
	if (!color.set) return out;
	color_lin_srgb_to_xyz_c(color.r, color.g, color.b, &x, &y, &z);
	out.x = (float)x;
	out.y = (float)y;
	out.z = (float)z;
	return out;
}

FormaLab forma_color_to_lab(FormaColor color) {
	FormaLab out = {0.0f, 0.0f, 0.0f};
	if (!color.set) return out;
	color_lin_to_lab_c(color.r, color.g, color.b, &out);
	return out;
}

FormaLCh forma_color_to_lch(FormaColor color) {
	FormaLCh out = {0.0f, 0.0f, 0.0f};
	FormaLab lab;
	double c, h;
	if (!color.set) return out;
	color_lin_to_lab_c(color.r, color.g, color.b, &lab);
	c = sqrt((double)lab.a * lab.a + (double)lab.b * lab.b);
	if (lab.a == 0.0f && lab.b == 0.0f) h = 0.0;
	else {
		h = atan2(lab.b, lab.a) * 180.0 / FORMA_COLOR_PI;
		if (h < 0.0) h += 360.0;
	}
	out.l = lab.l;
	out.c = (float)c;
	out.h_deg = (float)h;
	return out;
}

FormaOKLab forma_color_to_oklab(FormaColor color) {
	FormaOKLab out = {0.0f, 0.0f, 0.0f};
	double l, a, b;
	if (!color.set) return out;
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	out.l = (float)l;
	out.a = (float)a;
	out.b = (float)b;
	return out;
}

FormaOKLCh forma_color_to_oklch(FormaColor color) {
	FormaOKLCh out = {0.0f, 0.0f, 0.0f};
	double l, a, b, c, h;
	if (!color.set) return out;
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	c = sqrt(a * a + b * b);
	if (a == 0.0 && b == 0.0) h = 0.0;
	else {
		h = atan2(b, a) * 180.0 / FORMA_COLOR_PI;
		if (h < 0.0) h += 360.0;
	}
	out.l = (float)l;
	out.c = (float)c;
	out.h_deg = (float)h;
	return out;
}

FormaHSL forma_color_to_hsl(FormaColor color) {
	FormaHSL out = {0.0f, 0.0f, 0.0f};
	double er, eg, eb, mx, mn, l, d, s, h;
	if (!color.set) return out;
	er = color_srgb_encode_c(color.r);
	eg = color_srgb_encode_c(color.g);
	eb = color_srgb_encode_c(color.b);
	mx = fmax(er, fmax(eg, eb));
	mn = fmin(er, fmin(eg, eb));
	l = (mx + mn) / 2.0;
	d = mx - mn;
	s = (mx == mn) ? 0.0 : d / (1.0 - fabs(2.0 * l - 1.0));
	h = color_hue_from_rgb_c(er, eg, eb, d);
	out.h_deg = (float)h;
	out.s = (float)s;
	out.l = (float)l;
	return out;
}

FormaHSV forma_color_to_hsv(FormaColor color) {
	FormaHSV out = {0.0f, 0.0f, 0.0f};
	double er, eg, eb, mx, mn, d, s, v, h;
	if (!color.set) return out;
	er = color_srgb_encode_c(color.r);
	eg = color_srgb_encode_c(color.g);
	eb = color_srgb_encode_c(color.b);
	mx = fmax(er, fmax(eg, eb));
	mn = fmin(er, fmin(eg, eb));
	v = mx;
	d = mx - mn;
	s = (mx == 0.0) ? 0.0 : d / mx;
	h = color_hue_from_rgb_c(er, eg, eb, d);
	out.h_deg = (float)h;
	out.s = (float)s;
	out.v = (float)v;
	return out;
}

FormaHWB forma_color_to_hwb(FormaColor color) {
	FormaHWB out = {0.0f, 0.0f, 0.0f};
	FormaHSV hsv;
	double er, eg, eb, mx, mn;
	if (!color.set) return out;
	er = color_srgb_encode_c(color.r);
	eg = color_srgb_encode_c(color.g);
	eb = color_srgb_encode_c(color.b);
	mx = fmax(er, fmax(eg, eb));
	mn = fmin(er, fmin(eg, eb));
	hsv = forma_color_to_hsv(color);
	out.h_deg = hsv.h_deg;
	out.w = (float)mn;
	out.b = (float)(1.0 - mx);
	return out;
}

FormaDisplayP3 forma_color_to_display_p3(FormaColor color) {
	FormaDisplayP3 out = {0.0f, 0.0f, 0.0f};
	double x, y, z, pr, pg, pb;
	if (!color.set) return out;
	color_lin_srgb_to_xyz_c(color.r, color.g, color.b, &x, &y, &z);
	color_xyz_to_lin_p3_c(x, y, z, &pr, &pg, &pb);
	out.r = (float)color_srgb_encode_c(pr);
	out.g = (float)color_srgb_encode_c(pg);
	out.b = (float)color_srgb_encode_c(pb);
	return out;
}

/* ---------------- операции ---------------- */

FormaColor forma_color_mix(FormaColor a, FormaColor b, float t, FormaColorMix space) {
	double tt;
	if (!a.set || !b.set) return forma_color_unset();
	if (!(t >= 0.0f)) t = 0.0f; /* NaN/отрицательные */
	if (t > 1.0f) t = 1.0f;
	if (t == 0.0f) return a; /* концевые точки — вход байт-в-байт */
	if (t == 1.0f) return b;
	tt = t;
	{
		double out_a = (double)a.a + ((double)b.a - (double)a.a) * tt;
		double r = 0, g = 0, bl = 0;
		switch (space) {
			case FORMA_COLOR_MIX_LINEAR: {
				r = a.r + (b.r - a.r) * tt;
				g = a.g + (b.g - a.g) * tt;
				bl = a.b + (b.b - a.b) * tt;
				break;
			}
			case FORMA_COLOR_MIX_OKLAB: {
				double la, aa, ba, lb, ab, bb;
				color_lin_to_oklab_c(a.r, a.g, a.b, &la, &aa, &ba);
				color_lin_to_oklab_c(b.r, b.g, b.b, &lb, &ab, &bb);
				color_oklab_to_lin_c(la + (lb - la) * tt, aa + (ab - aa) * tt, ba + (bb - ba) * tt, &r, &g, &bl);
				break;
			}
			case FORMA_COLOR_MIX_OKLCH: {
				double la, aa, ba, lb, ab, bb;
				double ca, ha, cb, hb, cm, hm, hr;
				color_lin_to_oklab_c(a.r, a.g, a.b, &la, &aa, &ba);
				color_lin_to_oklab_c(b.r, b.g, b.b, &lb, &ab, &bb);
				ca = sqrt(aa * aa + ba * ba);
				cb = sqrt(ab * ab + bb * bb);
				ha = (aa == 0.0 && ba == 0.0) ? 0.0 : atan2(ba, aa) * 180.0 / FORMA_COLOR_PI;
				hb = (ab == 0.0 && bb == 0.0) ? 0.0 : atan2(bb, ab) * 180.0 / FORMA_COLOR_PI;
				if (ha < 0.0) ha += 360.0;
				if (hb < 0.0) hb += 360.0;
				cm = ca + (cb - ca) * tt;
				hm = color_norm_deg_c(ha + (fmod(hb - ha + 540.0, 360.0) - 180.0) * tt);
				hr = hm * FORMA_COLOR_PI / 180.0;
				color_oklab_to_lin_c(la + (lb - la) * tt, cm * cos(hr), cm * sin(hr), &r, &g, &bl);
				break;
			}
			case FORMA_COLOR_MIX_SRGB:
			case FORMA_COLOR_MIX_UNSET:
			default: {
				double ar = color_srgb_encode_c(a.r), ag = color_srgb_encode_c(a.g), ab2 = color_srgb_encode_c(a.b);
				double br = color_srgb_encode_c(b.r), bg = color_srgb_encode_c(b.g), bb2 = color_srgb_encode_c(b.b);
				r = color_srgb_decode_c(ar + (br - ar) * tt);
				g = color_srgb_decode_c(ag + (bg - ag) * tt);
				bl = color_srgb_decode_c(ab2 + (bb2 - ab2) * tt);
				break;
			}
		}
		return color_make_c(r, g, bl, out_a);
	}
}

FormaColor forma_color_lighten(FormaColor color, float amount) {
	double l, a, b, r, g, bl;
	if (!color.set || !isfinite(amount)) return forma_color_unset();
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	l = color_clamp01_c(l + amount);
	color_oklab_to_lin_c(l, a, b, &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_darken(FormaColor color, float amount) {
	double l, a, b, r, g, bl;
	if (!color.set || !isfinite(amount)) return forma_color_unset();
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	l = color_clamp01_c(l - amount);
	color_oklab_to_lin_c(l, a, b, &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_saturate(FormaColor color, float amount) {
	double l, a, b, c, h, r, g, bl, hr;
	if (!color.set || !isfinite(amount)) return forma_color_unset();
	if (amount < 0.0f) amount = 0.0f;
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	c = sqrt(a * a + b * b);
	h = (a == 0.0 && b == 0.0) ? 0.0 : atan2(b, a);
	c *= amount;
	hr = h;
	color_oklab_to_lin_c(l, c * cos(hr), c * sin(hr), &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_hue_rotate(FormaColor color, float amount_deg) {
	double l, a, b, c, h, r, g, bl;
	if (!color.set || !isfinite(amount_deg)) return forma_color_unset();
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	c = sqrt(a * a + b * b);
	h = atan2(b, a) + color_norm_deg_c(amount_deg) * FORMA_COLOR_PI / 180.0;
	color_oklab_to_lin_c(l, c * cos(h), c * sin(h), &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_invert(FormaColor color) {
	if (!color.set) return forma_color_unset();
	return color_make_c(
		1.0 - color_srgb_decode_c(color_srgb_encode_c(color.r)),
		1.0 - color_srgb_decode_c(color_srgb_encode_c(color.g)),
		1.0 - color_srgb_decode_c(color_srgb_encode_c(color.b)),
		color.a);
}

FormaColor forma_color_grayscale(FormaColor color) {
	double l, a, b, r, g, bl;
	if (!color.set) return forma_color_unset();
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	color_oklab_to_lin_c(l, 0.0, 0.0, &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_complementary(FormaColor color) {
	double l, a, b, c, h, r, g, bl;
	if (!color.set) return forma_color_unset();
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	c = sqrt(a * a + b * b);
	h = atan2(b, a) + FORMA_COLOR_PI;
	color_oklab_to_lin_c(l, c * cos(h), c * sin(h), &r, &g, &bl);
	return color_make_c(r, g, bl, color.a);
}

FormaColor forma_color_over(FormaColor src, FormaColor dst) {
	double oa, cr, cg, cb;
	if (!src.set || !dst.set) return forma_color_unset();
	oa = (double)src.a + (double)dst.a * (1.0 - (double)src.a);
	if (oa <= 0.0) return color_make_c(0.0, 0.0, 0.0, 0.0);
	cr = ((double)src.r * src.a + (double)dst.r * dst.a * (1.0 - (double)src.a)) / oa;
	cg = ((double)src.g * src.a + (double)dst.g * dst.a * (1.0 - (double)src.a)) / oa;
	cb = ((double)src.b * src.a + (double)dst.b * dst.a * (1.0 - (double)src.a)) / oa;
	return color_make_c(cr, cg, cb, oa);
}

float forma_color_luminance(FormaColor color) {
	if (!color.set) return 0.0f;
	return (float)(0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b);
}

float forma_color_contrast(FormaColor a, FormaColor b) {
	double l1 = forma_color_luminance(a);
	double l2 = forma_color_luminance(b);
	if (l1 < l2) { double t = l1; l1 = l2; l2 = t; }
	return (float)((l1 + 0.05) / (l2 + 0.05));
}

float forma_color_distance(FormaColor a, FormaColor b) {
	double la, aa, ba, lb, ab, bb, dl, da, db;
	if (!a.set || !b.set) return 0.0f;
	color_lin_to_oklab_c(a.r, a.g, a.b, &la, &aa, &ba);
	color_lin_to_oklab_c(b.r, b.g, b.b, &lb, &ab, &bb);
	dl = la - lb;
	da = aa - ab;
	db = ba - bb;
	return (float)sqrt(dl * dl + da * da + db * db);
}

float forma_color_delta_e2000(FormaColor a, FormaColor b) {
	FormaLab la, lb;
	double kL = 1.0, kC = 1.0, kH = 1.0;
	double c1, c2, cbar, g, a1p, a2p, c1p, c2p, h1p, h2p;
	double dlp, dcp, dhp, dhp_big, dh;
	double lbarp, cbarp, hbarp, t, dtheta, rc, sl, sc, sh, rt;
	if (!a.set || !b.set) return 0.0f;
	la = forma_color_to_lab(a);
	lb = forma_color_to_lab(b);
	c1 = sqrt((double)la.a * la.a + (double)la.b * la.b);
	c2 = sqrt((double)lb.a * lb.a + (double)lb.b * lb.b);
	cbar = (c1 + c2) / 2.0;
	g = 0.5 * (1.0 - sqrt(pow(cbar, 7.0) / (pow(cbar, 7.0) + pow(25.0, 7.0))));
	a1p = (1.0 + g) * la.a;
	a2p = (1.0 + g) * lb.a;
	c1p = sqrt(a1p * a1p + (double)la.b * la.b);
	c2p = sqrt(a2p * a2p + (double)lb.b * lb.b);
	h1p = (la.a == 0.0f && la.b == 0.0f) ? 0.0 : atan2(la.b, a1p) * 180.0 / FORMA_COLOR_PI;
	h2p = (lb.a == 0.0f && lb.b == 0.0f) ? 0.0 : atan2(lb.b, a2p) * 180.0 / FORMA_COLOR_PI;
	if (h1p < 0.0) h1p += 360.0;
	if (h2p < 0.0) h2p += 360.0;
	dlp = lb.l - la.l;
	dcp = c2p - c1p;
	dhp = 0.0;
	if (c1p * c2p != 0.0) {
		dhp = h2p - h1p;
		if (dhp > 180.0) dhp -= 360.0;
		else if (dhp < -180.0) dhp += 360.0;
	}
	dhp_big = 2.0 * sqrt(c1p * c2p) * sin(dhp * FORMA_COLOR_PI / 360.0);
	lbarp = (la.l + lb.l) / 2.0;
	cbarp = (c1p + c2p) / 2.0;
	hbarp = h1p + h2p;
	if (c1p * c2p != 0.0) {
		dh = fabs(h1p - h2p);
		if (dh > 180.0) hbarp = (h1p + h2p < 360.0) ? hbarp / 2.0 + 180.0 : hbarp / 2.0 - 180.0;
		else hbarp = hbarp / 2.0;
	}
	t = 1.0 - 0.17 * cos((hbarp - 30.0) * FORMA_COLOR_PI / 180.0) + 0.24 * cos(2.0 * hbarp * FORMA_COLOR_PI / 180.0)
		+ 0.32 * cos((3.0 * hbarp + 6.0) * FORMA_COLOR_PI / 180.0) - 0.20 * cos((4.0 * hbarp - 63.0) * FORMA_COLOR_PI / 180.0);
	dtheta = 30.0 * exp(-pow((hbarp - 275.0) / 25.0, 2.0));
	rc = 2.0 * sqrt(pow(cbarp, 7.0) / (pow(cbarp, 7.0) + pow(25.0, 7.0)));
	sl = 1.0 + 0.015 * pow(lbarp - 50.0, 2.0) / sqrt(20.0 + pow(lbarp - 50.0, 2.0));
	sc = 1.0 + 0.045 * cbarp;
	sh = 1.0 + 0.015 * cbarp * t;
	rt = -sin(2.0 * dtheta * FORMA_COLOR_PI / 180.0) * rc;
	return (float)sqrt(pow(dlp / (kL * sl), 2) + pow(dcp / (kC * sc), 2) + pow(dhp_big / (kH * sh), 2)
		+ rt * (dcp / (kC * sc)) * (dhp_big / (kH * sh)));
}

bool forma_color_close(FormaColor a, FormaColor b, float tol_deok) {
	if (!a.set && !b.set) return tol_deok >= 0.0f;
	if (!a.set || !b.set) return false;
	return forma_color_distance(a, b) <= tol_deok;
}

bool forma_color_in_srgb(FormaColor color) {
	if (!color.set) return true;
	return color.r >= 0.0f && color.r <= 1.0f
		&& color.g >= 0.0f && color.g <= 1.0f
		&& color.b >= 0.0f && color.b <= 1.0f;
}

FormaColor forma_color_clip_srgb(FormaColor color) {
	double l, a, b, c, h, lo, hi, best_r = 0.0, best_g = 0.0, best_b = 0.0;
	int i;
	if (!color.set) return forma_color_unset();
	if (forma_color_in_srgb(color)) return color;
	color_lin_to_oklab_c(color.r, color.g, color.b, &l, &a, &b);
	c = sqrt(a * a + b * b);
	h = atan2(b, a);
	lo = 0.0;
	hi = c;
	for (i = 0; i < 24; ++i) {
		double mid = (lo + hi) / 2.0;
		double r, g, bl;
		color_oklab_to_lin_c(l, mid * cos(h), mid * sin(h), &r, &g, &bl);
		/* строгое неравенство: результат обязан оставаться в гамуте
		 * и после конверсии в float32-хранение (RD-04) */
		if (r >= 0.0 && r <= 1.0 && g >= 0.0 && g <= 1.0 && bl >= 0.0 && bl <= 1.0) {
			lo = mid;
			best_r = r;
			best_g = g;
			best_b = bl;
		} else {
			hi = mid;
		}
	}
	return color_make_c(best_r, best_g, best_b, color.a);
}

/* ---------------- внутренняя граница вывода ---------------- */

void forma_color_encode_srgb8(FormaColor color, uint8_t out[4]) {
	if (!out) return;
	out[0] = color_srgb_encode_u8_c(color.set ? (double)color.r : 0.0);
	out[1] = color_srgb_encode_u8_c(color.set ? (double)color.g : 0.0);
	out[2] = color_srgb_encode_u8_c(color.set ? (double)color.b : 0.0);
	out[3] = color_alpha_u8_c(color.set ? (double)color.a : 0.0);
}

FORMA_EXTERN_C_END
