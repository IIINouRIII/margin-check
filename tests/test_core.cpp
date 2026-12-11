// Native test for the Margin Check core. Feeds point lists as text and checks
// the ordering, the loop length and the tube.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
int mc_parse(const unsigned char* data, int len);
void mc_reset();
void mc_summary(float* out);
int mc_build(float radius);
int mc_tube_triangles();
const float* mc_tube_positions();
const unsigned char* mc_export_stl(float radius, int* outLen);
int mc_point_count();
int mc_ordered();
int mc_closed();
}

static int failures = 0;

static void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

static bool run(const std::string& text, float* s) {
  mc_reset();
  int n = mc_parse((const unsigned char*)text.data(), (int)text.size());
  if (n <= 0) return false;
  if (mc_build(0.4f) != 0) return false;
  mc_summary(s);
  return true;
}

static double tubeVolume() {
  int tris = mc_tube_triangles();
  const float* p = mc_tube_positions();
  double v = 0;
  for (int t = 0; t < tris; t++) {
    const float* q = p + t * 9;
    double ax = q[0], ay = q[1], az = q[2];
    double bx = q[3], by = q[4], bz = q[5];
    double cx = q[6], cy = q[7], cz = q[8];
    v += (ax * (by * cz - bz * cy) + ay * (bz * cx - bx * cz) + az * (bx * cy - by * cx)) / 6.0;
  }
  return v;
}

int main() {
  float s[8];

  // A 10 x 10 square, given in order, no count line. The loop is closed with a
  // 10 mm return segment: 40 mm.
  const std::string square =
    "0 0 0\n10 0 0\n10 10 0\n0 10 0\n";
  check(run(square, s), "square parses");
  check(s[0] == 4, "square has 4 points");
  check(s[2] == 0, "square is kept in the given order");
  check(s[3] == 0, "square is not closed as given");
  check(std::fabs(s[1] - 40.0f) < 0.01f, "square loop is 40 mm");
  check(mc_tube_triangles() > 0, "square builds a tube");

  // The same square with the closing point repeated is closed.
  const std::string closedSquare =
    "0 0 0\n10 0 0\n10 10 0\n0 10 0\n0 0 0\n";
  check(run(closedSquare, s), "closed square parses");
  check(mc_closed() == 1, "repeated first point counts as closed");
  check(std::fabs(s[1] - 40.0f) < 0.01f, "closed square loop is 40 mm");

  // exocad writes the count on its own line, and the points may sit on one line.
  const std::string counted =
    "4\n0 0 0 10 0 0 10 10 0 0 10 0\n";
  check(run(counted, s), "count line and one line of points parse");
  check(s[0] == 4, "count line is not taken as a point");

  // A comment line is ignored.
  const std::string commented =
    "# margin for tooth 14\n0 0 0\n10 0 0\n10 10 0\n0 10 0\n";
  check(run(commented, s), "comment line is ignored");
  check(s[0] == 4, "comment line is not taken as a point");

  // A shuffled circle is a cloud: it gets sorted, and the loop is the circle.
  const int N = 64;
  const float R = 5.0f;
  std::string circle;
  for (int i = 0; i < N; i++) {
    int k = (i * 37) % N; // a fixed shuffle
    double a = 2.0 * 3.14159265358979 * k / N;
    char buf[80];
    std::snprintf(buf, sizeof(buf), "%.5f %.5f 0\n", R * std::cos(a), R * std::sin(a));
    circle += buf;
  }
  check(run(circle, s), "shuffled circle parses");
  check(s[0] == N, "shuffled circle keeps every point");
  check(mc_ordered() == 1, "shuffled circle is sorted by nearest neighbour");
  check(std::fabs(s[1] - 2.0 * 3.14159265358979 * R) < 0.2, "sorted circle length is 2 pi r");

  // Tube volume: an eight sided ring of radius r has an area of 2 sqrt(2) r^2.
  double expected = (double)s[1] * 2.0 * std::sqrt(2.0) * 0.4 * 0.4;
  double vol = tubeVolume();
  check(vol > 0, "tube faces point outwards (positive volume)");
  check(std::fabs(vol - expected) / expected < 0.12, "tube volume matches an octagon profile");

  // Export.
  int len = 0;
  const unsigned char* stl = mc_export_stl(0.4f, &len);
  check(stl != 0 && len == 84 + mc_tube_triangles() * 50, "export is a binary STL");
  check(len == 84 + mc_tube_triangles() * 50, "export length matches the triangle count");

  // A larger diameter makes a bigger tube.
  int wide = 0;
  double volWide = 0;
  mc_build(0.8f);
  mc_export_stl(0.8f, &wide);
  volWide = tubeVolume();
  check(volWide > vol * 3.5, "a 0.8 mm tube is wider than a 0.4 mm one");

  // Rejections.
  mc_reset();
  const char* junk = "hello world";
  check(mc_parse((const unsigned char*)junk, 11) < 0, "text without numbers is rejected");
  mc_reset();
  const char* two = "1 2 3\n4 5 6\n";
  check(mc_parse((const unsigned char*)two, 11) < 0, "two points are rejected");

  std::printf("%s\n", failures ? "FAILED" : "ALL PASS");
  return failures ? 1 : 0;
}
