class DualGme < Formula
  desc "Plugin adapter for the stock Game_Music_Emu library (console music), for Dual"
  homepage "https://github.com/siriokds/homebrew-dual-audio/tree/main/modules/gme"
  # Same scheme as dual-openmpt: the library is Homebrew's (game-music-emu 0.6.6,
  # up to date with its main branch on 8 Dec 2026, built with the LGPL "Nuked"
  # YM2612), the adapter lives in this tap (modules/gme/plugin/). The "url" is
  # only formal: Homebrew always wants one; install() reads the adapter via __dir__.
  # The adapter unpacks packed GYM files (libgme refuses them) and starts HES and
  # KSS files from their first track that sounds.
  url "https://github.com/siriokds/homebrew-dual-audio.git", branch: "main"
  version "1.0.0"
  license "LGPL-2.1-or-later"

  livecheck do
    skip "the source is this same repository, no upstream version to track"
  end

  # The plugin already built (bottle, docs/bottle.md of Dual Rust): who installs does not
  # compile. Without a bottle for their system, Homebrew builds it as below.
  bottle do
    root_url "https://github.com/siriokds/homebrew-dual-audio/releases/download/bottles-2026-12-08"
    sha256 cellar: :any, arm64_golden_gate: "8f687d07b75bcab6caae507029ad3d33f64effd563388b4229bd558608c251d6"
  end

  # Same convention as the other dual-* modules: every dual-<name> lives under
  # /opt/homebrew/opt/dual-<name>/lib/, which is what the plugin loader scans.
  keg_only "kept under its own prefix, same convention as the other dual-* modules"

  depends_on "game-music-emu"

  uses_from_macos "zlib"

  def install
    plugin_src = Pathname.new(__dir__).parent/"modules/gme/plugin"
    gme = Formula["game-music-emu"]
    system ENV.cxx, "-std=c++17", "-shared", "-fPIC", "-O2",
           "-fvisibility=hidden", "-fvisibility-inlines-hidden",
           "-I#{gme.opt_include}",
           "-L#{gme.opt_lib}", "-lgme", "-lz",
           "-Wl,-rpath,#{gme.opt_lib}",
           "-o", "libdual_gme_plugin.dylib",
           plugin_src/"dual_gme_plugin.cpp"
    lib.install "libdual_gme_plugin.dylib"
  end

  test do
    assert_path_exists lib/"libdual_gme_plugin.dylib"
  end
end
