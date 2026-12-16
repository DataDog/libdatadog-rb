# frozen_string_literal: true

require "libdatadog"
require "open3"

module Smoke
  def self.run
    pkgconfig_folder = Libdatadog.pkgconfig_folder
    abort "FAIL: Libdatadog.pkgconfig_folder returned nil (no binaries for #{RUBY_PLATFORM}?)" unless pkgconfig_folder

    libdir = File.expand_path("../../lib", pkgconfig_folder)
    includedir = File.expand_path("../../include", pkgconfig_folder)

    # Inspect the installed gem's library, not an intermediate build artifact.
    library = RUBY_PLATFORM.include?("darwin") ? "libdatadog_profiling.dylib" : "libdatadog_profiling.so"
    validate_symbols!(File.join(libdir, library))

    src = File.expand_path("smoke_test.c", __dir__)
    out = File.expand_path("smoke_test", __dir__)

    cc = ENV.fetch("CC", "cc")
    compile_cmd = [cc, "-o", out, src, "-I#{includedir}", "-L#{libdir}", "-ldatadog_profiling", "-Wl,-rpath,#{libdir}"]
    puts "Compiling: #{compile_cmd.join(" ")}"
    unless system(*compile_cmd)
      abort "FAIL: compilation failed"
    end

    puts "Running: #{out}"
    unless system(out)
      abort "FAIL: smoke test binary exited with non-zero status"
    end

    puts "PASS"
  end

  def self.validate_symbols!(path, darwin: RUBY_PLATFORM.include?("darwin"))
    flags = darwin ? ["-gUj"] : ["-D", "--defined-only", "--format=posix"]
    output, error, status = Open3.capture3("nm", *flags, path)
    raise "nm failed for #{path}: #{error}" unless status.success?

    symbols = output.lines.map { |line| line.split.first }.compact
    symbols.map! { |symbol| symbol.sub(/\A_/, "") } if darwin
    raise "Expected more than 20 exported symbols in #{path}, got #{symbols.size}" unless symbols.size > 20

    # DDOG_* constants are part of the C API too. The exact Linux TLS name is
    # prescribed by OTel context sharing so external profilers can discover it.
    # https://github.com/open-telemetry/opentelemetry-specification/pull/4947
    unexpected = symbols.reject do |symbol|
      symbol.downcase.start_with?("ddog_", "blaze_") ||
        (!darwin && symbol == "otel_thread_ctx_v1")
    end
    unless unexpected.empty?
      raise "Unexpected exported symbols in #{path}: #{unexpected.sort.join(", ")}"
    end

    puts "Exported symbols OK: #{path} (#{symbols.size} symbols)"
  end
end

Smoke.run if $0 == __FILE__
