// margin - command line front end for the Margin Check core.
//
// Usage: margin points.xyz [--diameter 0.4] [--out margin.stl] [--json]

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
float mc_length();
}

static bool readFile(const char* path, std::vector<unsigned char>& out) {
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (size <= 0) { std::fclose(f); return false; }
  out.resize((size_t)size);
  size_t got = std::fread(out.data(), 1, out.size(), f);
  std::fclose(f);
  return got == out.size();
}

static bool writeFile(const char* path, const unsigned char* data, int len) {
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  size_t put = std::fwrite(data, 1, (size_t)len, f);
  std::fclose(f);
  return put == (size_t)len;
}

int main(int argc, char** argv) {
  const char* path = 0;
  const char* outPath = 0;
  float diameter = 0.4f;
  bool json = false;

  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--json")) json = true;
    else if (!std::strcmp(argv[i], "--diameter") && i + 1 < argc) diameter = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) outPath = argv[++i];
    else if (argv[i][0] != '-') path = argv[i];
  }

  if (!path) {
    std::fprintf(stderr, "usage: margin points.xyz [--diameter 0.4] [--out margin.stl] [--json]\n");
    return 2;
  }

  std::vector<unsigned char> bytes;
  if (!readFile(path, bytes)) {
    std::fprintf(stderr, "margin: cannot read %s\n", path);
    return 2;
  }

  mc_reset();
  int points = mc_parse(bytes.data(), (int)bytes.size());
  if (points <= 0) {
    std::fprintf(stderr, "margin: no usable point list (error %d)\n", points);
    return 1;
  }
  float radius = diameter * 0.5f;
  if (mc_build(radius) != 0) {
    std::fprintf(stderr, "margin: could not build the tube\n");
    return 1;
  }

  float s[8];
  mc_summary(s);
  const float* tube = mc_tube_positions();
  int tris = mc_tube_triangles();

  // Signed volume of the tube, to show that the faces point outwards.
  double volume = 0;
  for (int t = 0; t < tris; t++) {
    const float* p = tube + t * 9;
    double ax = p[0], ay = p[1], az = p[2];
    double bx = p[3], by = p[4], bz = p[5];
    double cx = p[6], cy = p[7], cz = p[8];
    volume += (ax * (by * cz - bz * cy) + ay * (bz * cx - bx * cz) + az * (bx * cy - by * cx)) / 6.0;
  }

  const char* written = 0;
  int outLen = 0;
  const unsigned char* data = 0;
  if (outPath) {
    data = mc_export_stl(radius, &outLen);
    if (!data || outLen <= 0 || !writeFile(outPath, data, outLen)) {
      std::fprintf(stderr, "margin: cannot write %s\n", outPath);
      return 1;
    }
    written = outPath;
  }

  if (json) {
    std::printf("{\n");
    std::printf("  \"file\": \"%s\",\n", path);
    std::printf("  \"points\": %d,\n", points);
    std::printf("  \"order\": \"%s\",\n", mc_ordered() ? "sorted" : "as given");
    std::printf("  \"closedInput\": %s,\n", mc_closed() ? "true" : "false");
    std::printf("  \"lengthMm\": %.4f,\n", s[1]);
    std::printf("  \"diameterMm\": %.3f,\n", diameter);
    std::printf("  \"tubeTriangles\": %d,\n", tris);
    std::printf("  \"tubeVolumeMm3\": %.4f,\n", volume);
    std::printf("  \"sizeMm\": [%.4f, %.4f, %.4f]%s\n", s[5], s[6], s[7], written ? "," : "");
    if (written) std::printf("  \"written\": \"%s\"\n", written);
    std::printf("}\n");
    return 0;
  }

  std::printf("file        %s\n", path);
  std::printf("points      %d (%s)\n", points, mc_ordered() ? "sorted by nearest neighbour" : "as given");
  std::printf("closed      %s\n", mc_closed() ? "yes" : "no, closed automatically");
  std::printf("length      %.3f mm\n", s[1]);
  std::printf("diameter    %.3f mm\n", diameter);
  std::printf("tube        %d triangles, %.3f mm3\n", tris, volume);
  std::printf("size        %.2f x %.2f x %.2f mm\n", s[5], s[6], s[7]);
  if (written) std::printf("written     %s\n", written);
  return 0;
}
