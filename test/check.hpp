// Minimal test helpers.
#pragma once
#include <cmath>
#include <cstdio>

static int g_checks = 0;
static int g_failures = 0;
static const char* g_test = "";

#define TEST(name) \
	static void name(); \
	static void name()

#define RUN(name) \
	do { \
		g_test = #name; \
		name(); \
	} while (0)

#define CHECK(cond) \
	do { \
		g_checks++; \
		if (!(cond)) { \
			g_failures++; \
			std::printf("FAIL %s (%s:%d): %s\n", g_test, __FILE__, __LINE__, #cond); \
		} \
	} while (0)

#define CHECK_EQ(a, b) \
	do { \
		g_checks++; \
		double _a = (double) (a), _b = (double) (b); \
		if (_a != _b) { \
			g_failures++; \
			std::printf("FAIL %s (%s:%d): %s == %s  (got %g, want %g)\n", g_test, __FILE__, __LINE__, #a, #b, _a, _b); \
		} \
	} while (0)

#define CHECK_NEAR(a, b, eps) \
	do { \
		g_checks++; \
		double _a = (double) (a), _b = (double) (b); \
		if (!(std::fabs(_a - _b) <= (eps))) { \
			g_failures++; \
			std::printf("FAIL %s (%s:%d): %s ~= %s  (got %g, want %g)\n", g_test, __FILE__, __LINE__, #a, #b, _a, _b); \
		} \
	} while (0)

static inline int report() {
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}
