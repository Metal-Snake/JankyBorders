# JankyBorders fork by Metal-Snake, installed as the command "borders".
class Jankyborders < Formula
  desc "Window border system for macOS with themes and dark/light mode support"
  homepage "https://github.com/Metal-Snake/JankyBorders"
  url "https://github.com/Metal-Snake/JankyBorders/archive/refs/tags/v2.2.0.tar.gz"
  sha256 "1fe524ce04b1671af0c8f101b494b610531e7f5180efc8056ac18d928ef57009"
  license "GPL-3.0-only"
  head "https://github.com/Metal-Snake/JankyBorders.git", branch: "main"

  livecheck do
    url :stable
    strategy :github_latest
  end

  depends_on macos: :sonoma

  conflicts_with "felixkratz/formulae/borders", because: "both install the `borders` command"

  # The makefile links private macOS frameworks (SkyLight); Homebrew's
  # compiler shims would get in the way.
  env :std

  def install
    ENV.delete("CFLAGS")
    ENV.delete("LDFLAGS")
    system "make"
    # Ad-hoc signature, so macOS keeps permissions such as Accessibility
    # attached to the same binary.
    system "codesign", "--force", "-s", "-", "bin/borders"
    bin.install "bin/borders"
    man1.install "docs/borders.1"
    pkgshare.install "themes"
  end

  # brew upgrade replaces the program but leaves a running service on the
  # old one; restart it, if it is loaded, so fixes take effect at once.
  def post_install
    quiet_system "/bin/launchctl", "kickstart", "-k",
                 "gui/#{Process.uid}/#{plist_name}"
  end

  service do
    run opt_bin/"borders"
    environment_variables PATH: std_service_path_env, LANG: "en_US.UTF-8"
    keep_alive true
    process_type :interactive
    log_path var/"log/jankyborders/borders.out.log"
    error_log_path var/"log/jankyborders/borders.err.log"
  end

  def caveats
    <<~EOS
      Pick a theme from a list with
        borders theme
      Your own themes live in ~/.config/borders/themes; the built-in ones in
      #{opt_pkgshare}/themes are selected as builtin/<name>, e.g.
        borders theme builtin/hacker/gibson
      Copy one into your folder to change it.
      After each upgrade, borders asks once for the Accessibility permission
      (Device Control and Data Access on macOS 27): switch borders on, and
      remove the entries of older versions. accessibility_prompt=off in
      ~/.config/borders/config never asks.
      An existing bordersrc is still read, but deprecated: move it into the
      themes folder. Old configuration scripts are converted, not run.
    EOS
  end

  test do
    assert_match "borders-v#{version}", shell_output("#{bin}/borders --version")
  end
end
