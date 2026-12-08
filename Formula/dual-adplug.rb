class DualAdplug < Formula
  desc "AdPlug built from its main branch + plugin adapter, for Dual"
  homepage "https://github.com/siriokds/homebrew-dual-audio/tree/main/modules/adplug"
  # AdPlug from its main branch at a fixed commit, not release 2.4 (the stock
  # Homebrew "adplug"): after 2.4 came the players for FM-Kingtracker (.fmk),
  # MusicV (.wm) and Miles XMIDI (.xmi), and many fixes. Same road as
  # dual-sidplayfp: the library is built here, the adapter lives in this tap
  # (modules/adplug/plugin/). AdPlug is LGPL: built as a static library and
  # linked into the plugin, which is open source like the rest of this tap.
  # To move to a newer commit: change the url and sha256, run the tests of
  # Dual Rust's docs/audio-estensioni-prova.md, raise "version" and the block's.
  url "https://github.com/adplug/adplug/archive/3d9457ac91121302a752577b2bf063b4aea202b8.tar.gz"
  version "1.1.0"
  sha256 "ffe2e2d738e21d4af71577dd86c5efc083dd0a34a14d89c16d505412ed7f48e1"
  license "LGPL-2.1-or-later"

  livecheck do
    skip "AdPlug at a commit of its main branch, moved by hand after a test"
  end

  # The plugin already built (bottle, docs/bottle.md of Dual Rust): who installs does not
  # compile. Without a bottle for their system, Homebrew builds it as below.
  bottle do
    root_url "https://github.com/siriokds/homebrew-dual-audio/releases/download/bottles-2026-12-08"
    sha256 cellar: :any, arm64_golden_gate: "5a53c9d9246aa66b7c9fe686fc70e45376af57b2b53dc2b67f35e13a4c15d791"
  end

  # Same convention as the other dual-* modules: every dual-<name> lives under
  # /opt/homebrew/opt/dual-<name>/lib/, which is what the plugin loader scans.
  keg_only "kept under its own prefix, same convention as the other dual-* modules"

  depends_on "cmake" => :build
  depends_on "libbinio"

  def install
    # AdPlug's CMake looks for libbinio's CMake package, which Homebrew's
    # libbinio (autotools) does not ship: a three-line one points at it.
    binio = formula_opt_prefix("libbinio")
    (buildpath/"binio-cmake/libbinioConfig.cmake").write <<~CMAKE
      add_library(libbinio::libbinio SHARED IMPORTED)
      set_target_properties(libbinio::libbinio PROPERTIES
        IMPORTED_LOCATION "#{binio}/lib/libbinio.dylib"
        INTERFACE_INCLUDE_DIRECTORIES "#{binio}/include;#{binio}/include/libbinio")
    CMAKE
    system "cmake", "-S", ".", "-B", "build",
           "-DBUILD_SHARED_LIBS=OFF", "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
           "-Dadplug_INCLUDE_TEST=OFF", "-Dadplug_INCLUDE_PACKAGING=OFF",
           "-Dlibbinio_DIR=#{buildpath}/binio-cmake", *std_cmake_args
    system "cmake", "--build", "build"
    system "cmake", "--install", "build", "--prefix", buildpath/"stage" # headers only

    plugin_src = Pathname.new(__dir__).parent/"modules/adplug/plugin"
    cp plugin_src/"dual_adplug_plugin.cpp", buildpath
    cp plugin_src/"dual_audio_plugin.h", buildpath
    system ENV.cxx, "-std=c++17", "-shared", "-fPIC",
           "-fvisibility=hidden", "-fvisibility-inlines-hidden",
           "-I#{buildpath}/stage/include",
           "-I#{binio}/include/libbinio",
           "-o", "libdual_adplug_plugin.dylib",
           buildpath/"dual_adplug_plugin.cpp", "build/src/libadplug.a",
           "-L#{binio}/lib", "-lbinio", "-Wl,-rpath,#{binio}/lib"
    lib.install "libdual_adplug_plugin.dylib"
  end

  test do
    assert_path_exists lib/"libdual_adplug_plugin.dylib"
  end
end
