# frozen_string_literal: true

require_relative "run"

RSpec.describe Smoke, ".validate_symbols!" do
  let(:path) { "/path with spaces/libdatadog_profiling.so" }
  let(:symbols) { (1..21).map { |i| "ddog_function_#{i}" } }
  let(:output) { symbols.map { |symbol| "#{symbol} T 1000 10\n" }.join }
  let(:error) { "bad object" }
  let(:status) { instance_double(Process::Status, success?: true) }

  before do
    allow(Open3).to receive(:capture3) { [output, error, status] }
    allow($stdout).to receive(:puts)
  end

  def validate(darwin: false)
    described_class.validate_symbols!(path, darwin: darwin)
  end

  it "reads only defined dynamic symbols on Linux without shell interpolation" do
    expect(Open3).to receive(:capture3)
      .with("nm", "-D", "--defined-only", "--format=posix", path)
      .and_return([output, error, status])
    expect { validate }.not_to raise_error
  end

  it "accepts public functions and uppercase C API constants" do
    symbols.concat(["ddog_prof_Profile_new", "DDOG_PROF_STRINGID2_EMPTY", "blaze_symbolize"])
    expect { validate }.not_to raise_error
  end

  it "accepts the exact OTel TLS symbol on Linux" do
    symbols << "otel_thread_ctx_v1"
    expect { validate }.not_to raise_error
  end

  it "does not allow arbitrary OTel symbols or case variants" do
    symbols.concat(["otel_thread_ctx_v1_extra", "otel_thread_ctx_v2", "OTEL_THREAD_CTX_V1"])
    expect { validate }.to raise_error(/Unexpected exported symbols.*OTEL_THREAD_CTX_V1.*otel_thread_ctx_v1_extra.*otel_thread_ctx_v2/)
  end

  it "reports accidental C and Rust exports" do
    symbols.concat(["malloc", "_ZN4oops4leakE"])
    expect { validate }.to raise_error(/Unexpected exported symbols.*_ZN4oops4leakE, malloc/)
  end

  it "does not strip a leading underscore on Linux" do
    symbols << "_ddog_surprise"
    expect { validate }.to raise_error(/Unexpected exported symbols.*_ddog_surprise/)
  end

  it "rejects an empty symbol table" do
    symbols.clear
    expect { validate }.to raise_error(/Expected more than 20 exported symbols.*got 0/)
  end

  it "rejects an implausibly small symbol table" do
    symbols.pop
    expect { validate }.to raise_error(/Expected more than 20 exported symbols.*got 20/)
  end

  it "rejects failed inspection even when stdout contains plausible symbols" do
    allow(status).to receive(:success?).and_return(false)
    expect { validate }.to raise_error(/nm failed.*bad object/)
  end

  it "fails when nm is unavailable" do
    allow(Open3).to receive(:capture3).and_raise(Errno::ENOENT, "nm")
    expect { validate }.to raise_error(Errno::ENOENT)
  end

  context "on macOS" do
    let(:output) { symbols.map { |symbol| "_#{symbol}\n" }.join }

    it "reads defined external symbols and removes Mach-O's leading underscore" do
      symbols.concat(["DDOG_PROF_STRINGID2_EMPTY", "blaze_symbolize"])
      expect(Open3).to receive(:capture3).with("nm", "-gUj", path)
        .and_return([output, error, status])
      expect { validate(darwin: true) }.not_to raise_error
    end

    it "does not allow the Linux-only TLS symbol" do
      symbols << "otel_thread_ctx_v1"
      expect { validate(darwin: true) }.to raise_error(/Unexpected exported symbols.*otel_thread_ctx_v1/)
    end

    it "rejects unexpected external symbols" do
      symbols << "malloc"
      expect { validate(darwin: true) }.to raise_error(/Unexpected exported symbols.*malloc/)
    end
  end
end
