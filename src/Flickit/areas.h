#pragma once
// Areas: the level's meshes grouped by where they are, so that the game's scene draw (0x004BB970), which
// goes through every mesh of the level for every frame it draws, is handed only the meshes of the areas
// the camera can see. Pure: no game addresses here (areas_game.cpp has them).
//
// An area is a square of the ground (Settings::size units a side, over x and z, at any height), and holds
// the meshes whose middles are in it. For each area: the middle of the box round its meshes' middles, how
// far the farthest of those is from it, its largest mesh, and the sphere round all of its meshes. An area
// is left out of a frame only when the game's own test would leave out every one of its meshes:
//
//   - The game's test (0x004BA220) puts a mesh's middle into the view (the matrix the scene is drawn with,
//     a point times the matrix, D3DXVec3Transform) and keeps it if its sphere is not wholly in front of
//     the near plane (-z + r >= near) and not wholly beyond any of the four sides: a*z -+ b*x <= r and
//     c*z +- d*y <= r, with a, b, c, d the game's own numbers for the sides. An area's sphere that is
//     wholly beyond a side has every mesh of it wholly beyond that side too. The sides' numbers and the
//     view need not be of length 1: how far a mesh can be from the area's middle in the view is the
//     view's stretch times that (Stretch), and the test allows for both.
//   - Far detail (fardetail.h) leaves out a mesh that is farther than its near distance plus its radius
//     and smaller on the screen than its pixels, or farther than the draw distance plus its radius. An area
//     whose nearest middle is past that for its largest mesh has all of its meshes left out. An area with a
//     mesh far detail never leaves out (the game's "never clipped by distance") is left to the sides.
//
// Each comparison keeps a margin of a unit (and a little more for big numbers), for the game's float sums.
// A mesh the game may move (a matrix of its own, rewritten each frame, colours that wibble) or too big for
// an area is in none: it is always handed over. The meshes are handed over in the game's own order, each
// group of the scene's list (the opaque ones, the semi-transparent ones, the ones sorted by distance and the
// rest) as a group of the shorter list.
#include <stdint.h>
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <vector>
#include <unordered_map>

#include "fardetail.h"

namespace Areas {
	enum : uint32_t { ALWAYS = 0xFFFFFFFFu };

	struct Settings {
		int size;       // the side of an area, in units; 0: no areas (the game goes through every mesh)
	};

	inline int ClampInt(int v, int lo, int hi) {
		return v < lo ? lo : (v > hi ? hi : v);
	}
	inline void SetDefaults(Settings& s) {
		s.size = 2000;
	}
	inline void Sanitize(Settings& s) {
		s.size = s.size <= 0 ? 0 : ClampInt(s.size, 250, 100000);
	}

	// One mesh of the scene's list, as read from the game
	struct Mesh {
		float c[3];     // the middle of its sphere
		float r;        // its radius
		bool always;    // the game may move it: always handed over
		bool exempt;    // far detail never leaves it out
	};

	struct Area {
		double mid[3];
		double spread;  // the farthest of its meshes' middles from mid
		double rmax;    // its largest radius
		double sphere;  // the sphere round all of them: the most of (distance from mid + radius)
		bool exempt;    // one of its meshes is never left out by far detail
		uint32_t count;
	};

	// What the game's test of a mesh is made with (0x004BA220)
	struct View {
		double m[16];       // the view, as the game has it (a point times the matrix)
		double nearPlane;   // [0x72DF28]
		double ax, bx;      // the sides left and right: a*z -+ b*x <= r
		double ay, by;      // and top and bottom: c*z +- d*y <= r
		double move[3];     // the scene's move (0, unless the game has one)
	};

	// What far detail is doing, for the areas: on and leaving something out, its settings, and the
	// pixels on the screen of a unit at a distance of one unit
	struct Far {
		bool on;
		FarDetail::Settings s;
		double pps;
	};

	// A point in the view (the game's own sum: x by the first column, y by the second, z by the third)
	inline void Into(const View& v, const double p[3], double out[3]) {
		const double* m = v.m;
		out[0] = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12];
		out[1] = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
		out[2] = p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14];
	}

	// The most the view stretches a distance: the length of a row for a camera's matrix (all rows of one
	// length and square to each other), else the root of the sum of all nine squares, which is never less
	inline double Stretch(const double m[16]) {
		const double* r[3] = { m, m + 4, m + 8 };
		double len[3];
		double frob = 0.0;
		for (int i = 0; i < 3; i++) {
			len[i] = sqrt(r[i][0] * r[i][0] + r[i][1] * r[i][1] + r[i][2] * r[i][2]);
			frob += len[i] * len[i];
		}
		frob = sqrt(frob);
		if (!(frob == frob) || frob > 1.0e12) {
			return 1.0e12;
		}
		const double most = len[0] > len[1] ? (len[0] > len[2] ? len[0] : len[2]) : (len[1] > len[2] ? len[1] : len[2]);
		const double least = len[0] < len[1] ? (len[0] < len[2] ? len[0] : len[2]) : (len[1] < len[2] ? len[1] : len[2]);
		if (!(most > 0.0)) {
			return frob;
		}
		bool square = most - least <= 1.0e-4 * most;
		for (int i = 0; i < 3 && square; i++) {
			for (int j = i + 1; j < 3 && square; j++) {
				const double dot = r[i][0] * r[j][0] + r[i][1] * r[j][1] + r[i][2] * r[j][2];
				square = fabs(dot) <= 1.0e-4 * most * most;
			}
		}
		return square ? most * (1.0 + 1.0e-4) : frob;
	}

	// The margin a comparison keeps: a unit, and a little more for big numbers
	inline double Margin(double a, double b) {
		return 1.0 + 1.0e-5 * (fabs(a) + fabs(b));
	}

	// Whether every mesh of an area is left out of a view: by the game's test, or by far detail.
	// stretch: Stretch(v.m). Never true for numbers that are not numbers.
	inline bool Hidden(const Area& a, const View& v, double stretch, const Far& rule) {
		if (a.count == 0) {
			return true;
		}
		const double p[3] = { a.mid[0] + v.move[0], a.mid[1] + v.move[1], a.mid[2] + v.move[2] };
		double q[3];
		Into(v, p, q);
		const double x = q[0], y = q[1], z = q[2];
		// The near plane: every mesh wholly in front of it
		const double kn = stretch > 1.0 ? stretch : 1.0;
		const double nearSide = -z + kn * a.sphere;
		if (nearSide + Margin(z, kn * a.sphere) < v.nearPlane) {
			return true;
		}
		// The sides
		const double nx = sqrt(v.ax * v.ax + v.bx * v.bx) * stretch;
		const double ny = sqrt(v.ay * v.ay + v.by * v.by) * stretch;
		const double kx = (nx > 1.0 ? nx : 1.0) * a.sphere;
		const double ky = (ny > 1.0 ? ny : 1.0) * a.sphere;
		const double sides[4] = { v.ax * z - v.bx * x, v.ax * z + v.bx * x, v.ay * z + v.by * y, v.ay * z - v.by * y };
		for (int i = 0; i < 4; i++) {
			const double k = i < 2 ? kx : ky;
			if (sides[i] > k + Margin(sides[i], k)) {
				return true;
			}
		}
		// Far detail (which leaves nothing out without a perspective view: FarDetail::Shown)
		if (!rule.on || a.exempt || !(rule.pps > 0.0) || !FarDetail::Active(rule.s)) {
			return false;
		}
		const double dmin = sqrt(x * x + y * y + z * z) - stretch * a.spread;
		if (!(dmin > 0.0)) {
			return false;
		}
		const double m = Margin(dmin, a.rmax);
		if (rule.s.farUnits > 0 && dmin > (double)rule.s.farUnits + a.rmax + m) {
			return true;
		}
		if (rule.s.pixels > 0 && dmin > (double)rule.s.nearUnits + a.rmax + m && a.rmax * rule.pps + m < (double)rule.s.pixels * dmin) {
			return true;
		}
		return false;
	}

	// The game's own test of one mesh (0x004BA220), the way it comes out in doubles: for the tests
	inline bool GameSees(const float c[3], float r, const View& v) {
		const double p[3] = { (double)c[0] + v.move[0], (double)c[1] + v.move[1], (double)c[2] + v.move[2] };
		double q[3];
		Into(v, p, q);
		const double x = q[0], y = q[1], z = q[2];
		if (!(v.nearPlane <= (double)r - z)) {
			return !(v.nearPlane == v.nearPlane) || !(z == z) || !(r == r);     // the game's compare passes a NaN
		}
		if (v.ax * z - v.bx * x > r || v.ax * z + v.bx * x > r) {
			return false;
		}
		if (v.ay * z + v.by * y > r || v.ay * z - v.by * y > r) {
			return false;
		}
		return true;
	}

	// Where the groups of a scene's list end: the opaque ones [0, g0), the semi-transparent ones [g0, g1),
	// the ones sorted by distance [g1, g1 + g2n), the rest [g1 + g2n, total)
	struct Groups {
		uint32_t g0;
		uint32_t g1;
		uint32_t g2n;
		uint32_t total;
	};
	inline bool Sound(const Groups& g) {
		return g.g0 <= g.g1 && g.g1 <= g.total && g.g2n <= g.total - g.g1;
	}

	// The meshes of one call of the game's scene draw: of the groups it draws (opaque: the first;
	// rest: the other three), those in no area or in an area kept, in the game's order. out has room for
	// in.total. Returns how many; outGroups says where its groups end (a group not drawn is empty).
	inline uint32_t Compact(const uintptr_t* list, const Groups& in, const uint32_t* areaOf, const uint8_t* keep,
		bool opaque, bool rest, uintptr_t* out, Groups& outGroups) {
		uint32_t n = 0;
		const uint32_t ends[4] = { in.g0, in.g1, in.g1 + in.g2n, in.total };
		uint32_t counts[4] = { 0, 0, 0, 0 };
		uint32_t from = 0;
		for (int g = 0; g < 4; g++) {
			const uint32_t to = ends[g];
			if (g == 0 ? opaque : rest) {
				const uint32_t before = n;
				for (uint32_t i = from; i < to; i++) {
					const uint32_t a = areaOf[i];
					if (a == ALWAYS || keep[a]) {
						out[n++] = list[i];
					}
				}
				counts[g] = n - before;
			}
			from = to;
		}
		outGroups.g0 = counts[0];
		outGroups.g1 = counts[0] + counts[1];
		outGroups.g2n = counts[2];
		outGroups.total = n;
		return n;
	}

	class Grouping {
	public:
		Grouping() : m_size(0), m_always(0) {}

		void Clear() {
			m_meshes.clear();
			m_areaOf.clear();
			m_areas.clear();
			m_always = 0;
		}

		// An area for each mesh, in the order of the scene's list
		void Build(const Mesh* meshes, uint32_t count, int size) {
			Clear();
			m_size = size;
			m_meshes.assign(meshes, meshes + count);
			m_areaOf.assign(count, (uint32_t)ALWAYS);
			if (size <= 0) {
				m_always = count;
				return;
			}
			std::unordered_map<uint64_t, uint32_t> index;
			index.reserve(count / 16 + 16);
			for (uint32_t i = 0; i < count; i++) {
				const Mesh& m = meshes[i];
				if (!Fits(m, size)) {
					m_always++;
					continue;
				}
				const int64_t kx = (int64_t)floor((double)m.c[0] / size);
				const int64_t kz = (int64_t)floor((double)m.c[2] / size);
				const uint64_t key = ((uint64_t)(uint32_t)(int32_t)kx << 32) | (uint64_t)(uint32_t)(int32_t)kz;
				std::unordered_map<uint64_t, uint32_t>::iterator it = index.find(key);
				uint32_t a;
				if (it == index.end()) {
					a = (uint32_t)m_areas.size();
					index[key] = a;
					Area fresh;
					memset(&fresh, 0, sizeof(fresh));
					m_areas.push_back(fresh);
				}
				else {
					a = it->second;
				}
				m_areaOf[i] = a;
			}
			// Each area: the box round its meshes' middles, then the rest from its middle
			std::vector<double> lo(m_areas.size() * 3, 1.0e300), hi(m_areas.size() * 3, -1.0e300);
			for (uint32_t i = 0; i < count; i++) {
				const uint32_t a = m_areaOf[i];
				if (a == ALWAYS) {
					continue;
				}
				for (int k = 0; k < 3; k++) {
					const double v = meshes[i].c[k];
					if (v < lo[a * 3 + k]) lo[a * 3 + k] = v;
					if (v > hi[a * 3 + k]) hi[a * 3 + k] = v;
				}
			}
			for (size_t a = 0; a < m_areas.size(); a++) {
				for (int k = 0; k < 3; k++) {
					m_areas[a].mid[k] = 0.5 * (lo[a * 3 + k] + hi[a * 3 + k]);
				}
			}
			for (uint32_t i = 0; i < count; i++) {
				const uint32_t a = m_areaOf[i];
				if (a != ALWAYS) {
					Take(m_areas[a], meshes[i]);
				}
			}
		}

		// A mesh read again. If it has moved out of its area, or the game may move it now, it is always
		// handed over from now on. Returns true when that happened.
		bool Recheck(uint32_t i, const Mesh& now) {
			if (i >= m_meshes.size()) {
				return false;
			}
			Mesh& was = m_meshes[i];
			if (was.c[0] == now.c[0] && was.c[1] == now.c[1] && was.c[2] == now.c[2] && was.r == now.r
				&& was.always == now.always && was.exempt == now.exempt) {
				return false;
			}
			was = now;
			const uint32_t a = m_areaOf[i];
			if (a == ALWAYS) {
				return false;
			}
			Area& area = m_areas[a];
			if (!Fits(now, m_size) || !Inside(area, now)) {
				// (the area keeps its sphere: a little larger than it needs to be from now on)
				m_areaOf[i] = ALWAYS;
				m_always++;
				if (area.count > 0) {
					area.count--;
				}
				return true;
			}
			if (now.exempt) {
				area.exempt = true;
			}
			return false;
		}

		// Which areas a view leaves out: keep[a] is 1 for those it does not. Returns how many meshes are
		// in the areas kept (and in none).
		uint32_t Look(const View& v, const Far& rule, std::vector<uint8_t>& keep) const {
			keep.resize(m_areas.size());
			const double stretch = Stretch(v.m);
			uint32_t kept = m_always;
			for (size_t a = 0; a < m_areas.size(); a++) {
				keep[a] = Hidden(m_areas[a], v, stretch, rule) ? 0 : 1;
				if (keep[a]) {
					kept += m_areas[a].count;
				}
			}
			return kept;
		}

		uint32_t Count() const { return (uint32_t)m_meshes.size(); }
		uint32_t AreaCount() const { return (uint32_t)m_areas.size(); }
		uint32_t Always() const { return m_always; }
		const uint32_t* AreaOf() const { return m_areaOf.empty() ? 0 : &m_areaOf[0]; }
		const Area& AreaAt(uint32_t a) const { return m_areas[a]; }

	private:
		static bool Fits(const Mesh& m, int size) {
			if (m.always || !(m.r >= 0.0f) || !(m.r <= (float)size)) {
				return false;
			}
			for (int k = 0; k < 3; k++) {
				if (!(fabs((double)m.c[k]) < 1.0e7)) {
					return false;
				}
			}
			return true;
		}

		static double Off(const Area& a, const Mesh& m) {
			const double dx = m.c[0] - a.mid[0], dy = m.c[1] - a.mid[1], dz = m.c[2] - a.mid[2];
			return sqrt(dx * dx + dy * dy + dz * dz);
		}

		static void Take(Area& a, const Mesh& m) {
			const double d = Off(a, m);
			if (d > a.spread) a.spread = d;
			if (m.r > a.rmax) a.rmax = m.r;
			if (d + m.r > a.sphere) a.sphere = d + m.r;
			if (m.exempt) a.exempt = true;
			a.count++;
		}

		static bool Inside(const Area& a, const Mesh& m) {
			const double d = Off(a, m);
			return d <= a.spread && (double)m.r <= a.rmax && d + m.r <= a.sphere;
		}

		int m_size;
		uint32_t m_always;
		std::vector<Mesh> m_meshes;
		std::vector<uint32_t> m_areaOf;
		std::vector<Area> m_areas;
	};
}
