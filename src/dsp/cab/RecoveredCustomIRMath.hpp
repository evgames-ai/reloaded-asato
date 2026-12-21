#pragma once
namespace reloaded::dsp::cab::math {
// Recovered Microsoft CRT dispatch0 helpers used by the IR preparation.
// Qualified finite domains are documented in CAB.md and the oracle reports.
double irLog(double positive) noexcept;
double irExp(double exponent) noexcept;
double irSin(double radians) noexcept;
double irCos(double radians) noexcept;
double irHypot(double real,double imaginary) noexcept;
} // namespace reloaded::dsp::cab::math
