#pragma once

// AETHERIUS - FORJA: Tipos matemáticos leves e determinísticos para a simulação da forja.
// Sem dependências do Skyrim ou da STL, para compilar identicamente na DLL SKSE e nos testes nativos.

#if defined(_MSC_VER) && !defined(__clang__)
extern "C" double __cdecl sqrt(double);
#pragma intrinsic(sqrt)
#endif

namespace hb
{
	namespace m
	{
#if defined(_MSC_VER) && !defined(__clang__)
		inline double Sqrt(double a_x) { return a_x > 0.0 ? ::sqrt(a_x) : 0.0; }
#else
		inline double Sqrt(double a_x) { return a_x > 0.0 ? __builtin_sqrt(a_x) : 0.0; }
#endif
		inline double Abs(double a_x) { return a_x < 0.0 ? -a_x : a_x; }
		inline double Min(double a_a, double a_b) { return a_a < a_b ? a_a : a_b; }
		inline double Max(double a_a, double a_b) { return a_a > a_b ? a_a : a_b; }
		inline double Clamp(double a_x, double a_lo, double a_hi) { return a_x < a_lo ? a_lo : (a_x > a_hi ? a_hi : a_x); }

		constexpr double kPi = 3.14159265358979323846;

		inline double Sin(double a_x)
		{
			const double twoPi = 2.0 * kPi;
			double       k = a_x / twoPi;
			k = static_cast<double>(static_cast<long long>(k < 0.0 ? k - 0.5 : k + 0.5));
			double x = a_x - k * twoPi;
			if (x > kPi * 0.5) {
				x = kPi - x;
			} else if (x < -kPi * 0.5) {
				x = -kPi - x;
			}
			const double x2 = x * x;
			double       term = x;
			double       sum = x;
			for (int i = 1; i < 12; ++i) {
				term *= -x2 / ((2.0 * i) * (2.0 * i + 1.0));
				sum += term;
			}
			return sum;
		}

		inline double Cos(double a_x) { return Sin(a_x + kPi * 0.5); }

		inline double Atan(double a_z)
		{
			if (a_z < 0.0) {
				return -Atan(-a_z);
			}
			if (a_z > 1.0) {
				return kPi * 0.5 - Atan(1.0 / a_z);
			}
			// Aproximacao polinomial de alta precisao para z in [0, 1] (erro < 0.0005 rad)
			const double z2 = a_z * a_z;
			return a_z * (0.9998660 + z2 * (-0.3302995 + z2 * (0.1801410 + z2 * (-0.0851330 + z2 * 0.0208351))));
		}

		inline double Atan2(double a_y, double a_x)
		{
			if (a_x > 0.0) {
				return Atan(a_y / a_x);
			}
			if (a_x < 0.0) {
				return (a_y >= 0.0) ? (Atan(a_y / a_x) + kPi) : (Atan(a_y / a_x) - kPi);
			}
			if (a_y > 0.0) {
				return kPi * 0.5;
			}
			if (a_y < 0.0) {
				return -kPi * 0.5;
			}
			return 0.0;
		}
	}

	struct Vec3
	{
		double x{ 0.0 };
		double y{ 0.0 };
		double z{ 0.0 };

		Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		Vec3 operator-() const { return { -x, -y, -z }; }
		Vec3 operator*(double s) const { return { x * s, y * s, z * s }; }
		Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
		Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
		Vec3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }

		double Dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
		Vec3   Cross(const Vec3& o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
		double LengthSq() const { return x * x + y * y + z * z; }
		double Length() const { return m::Sqrt(LengthSq()); }
		Vec3   Normalized() const
		{
			const double l = Length();
			return l > 1e-12 ? *this * (1.0 / l) : Vec3{ 0.0, 0.0, 1.0 };
		}
	};

	struct Quat
	{
		double w{ 1.0 };
		double x{ 0.0 };
		double y{ 0.0 };
		double z{ 0.0 };

		Quat operator*(const Quat& o) const
		{
			return {
				w * o.w - x * o.x - y * o.y - z * o.z,
				w * o.x + x * o.w + y * o.z - z * o.y,
				w * o.y - x * o.z + y * o.w + z * o.x,
				w * o.z + x * o.y - y * o.x + z * o.w
			};
		}

		Quat Conjugate() const { return { w, -x, -y, -z }; }

		void Normalize()
		{
			const double l = m::Sqrt(w * w + x * x + y * y + z * z);
			if (l < 1e-12) {
				*this = {};
				return;
			}
			const double s = 1.0 / l;
			w *= s;
			x *= s;
			y *= s;
			z *= s;
		}

		Vec3 Rotate(const Vec3& v) const
		{
			const Vec3 q{ x, y, z };
			const Vec3 t = q.Cross(v) * 2.0;
			return v + t * w + q.Cross(t);
		}

		Vec3 InverseRotate(const Vec3& v) const { return Conjugate().Rotate(v); }

		static Quat FromAxisAngle(const Vec3& a_axis, double a_angle)
		{
			const Vec3   n = a_axis.Normalized();
			const double s = m::Sin(a_angle * 0.5);
			return { m::Cos(a_angle * 0.5), n.x * s, n.y * s, n.z * s };
		}

		static Quat Nlerp(const Quat& a_a, const Quat& a_b, double a_t)
		{
			const double dot = a_a.w * a_b.w + a_a.x * a_b.x + a_a.y * a_b.y + a_a.z * a_b.z;
			const double s = dot < 0.0 ? -1.0 : 1.0;
			Quat         q{
				a_a.w + (a_b.w * s - a_a.w) * a_t,
				a_a.x + (a_b.x * s - a_a.x) * a_t,
				a_a.y + (a_b.y * s - a_a.y) * a_t,
				a_a.z + (a_b.z * s - a_a.z) * a_t
			};
			q.Normalize();
			return q;
		}
	};

	struct Rng
	{
		unsigned int state{ 0x9E3779B9u };

		explicit Rng(unsigned int a_seed = 1)
		{
			unsigned int z = a_seed + 0x9E3779B9u;
			z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
			z = (z ^ (z >> 13)) * 0xC2B2AE35u;
			z ^= z >> 16;
			state = z ? z : 0x9E3779B9u;
		}

		unsigned int Next()
		{
			unsigned int s = state;
			s ^= s << 13;
			s ^= s >> 17;
			s ^= s << 5;
			state = s;
			return s;
		}

		double Uniform() { return (Next() >> 8) * (1.0 / 16777216.0); }
		double Range(double a_lo, double a_hi) { return a_lo + (a_hi - a_lo) * Uniform(); }
	};
}
