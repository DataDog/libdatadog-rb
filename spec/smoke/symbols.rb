# frozen_string_literal: true

require "open3"

module Smoke
  module Symbols
    def self.validate!(path, darwin: RUBY_PLATFORM.include?("darwin"))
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
end
