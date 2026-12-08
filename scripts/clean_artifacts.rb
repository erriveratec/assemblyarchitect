require 'fileutils'
require 'pathname'

root = File.expand_path('..', __dir__)
Dir.chdir(root)
tests = Dir['tests/*_test.c'].map { |path| File.basename(path, '.c') }.sort
binaries = ['assemblyArchitect', 'build/sanitize/assemblyArchitect',
            'build/tests/localization_validate', 'build/sanitize/tests/localization_validate'] +
           tests.flat_map { |name| ["build/tests/#{name}", "build/sanitize/tests/#{name}"] }
production_sources = Dir['source/**/*.c'].reject { |path| path == 'source/main.c' }
test_sources = Dir['tests/*.c']
variant_objects = %w[
  tr_tutorial/tutorial_tr.o
  trv_review/tutorial_review_trv.o
  tx_styled/text_tx.o
  tx_tutorial/text_tx.o
  cw_program/code_window_cw.o
  cw_tutorial/code_window_cw.o
  level_text/level_text_lt.o
  preferences/preferences_pf.o
]
test_build_roots = %w[build/tests build/sanitize/tests]
test_objects = test_build_roots.flat_map do |root|
  production = production_sources.map do |path|
    File.join(root, 'obj', 'source', path.delete_prefix('source/')).sub(/\.c\z/, '.o')
  end
  tests = test_sources.map do |path|
    File.join(root, 'obj', 'tests', File.basename(path, '.c') + '.o')
  end
  variants = variant_objects.map { |path| File.join(root, 'obj', 'variants', path) }
  (production + tests + variants).flat_map do |path|
    [path, path.sub(/\.o\z/, '.d')]
  end
end
artifacts = (
  binaries.flat_map { |path| [path, "#{path}.dSYM"] } + test_objects
).freeze

artifacts.each do |path|
  parts = Pathname.new(path).each_filename.to_a
  abort "Unsafe artifact path: #{path}" if Pathname.new(path).absolute? ||
    parts.include?('..') || path.match?(/[\*?\[\]]/) || path.end_with?('.swp')
  ancestor = File.dirname(path)
  until ancestor == '.'
    abort "Symlinked output ancestor: #{ancestor}" if File.symlink?(ancestor)
    ancestor = File.dirname(ancestor)
  end
  if path.end_with?('.dSYM')
    abort "Unexpected debug artifact: #{path}" if File.exist?(path) &&
      !File.directory?(path) && !File.symlink?(path)
  elsif File.directory?(path) && !File.symlink?(path)
    abort "Refusing directory in executable slot: #{path}"
  end
end

case ARGV
when ['--check']
  abort 'No test artifacts discovered' if tests.empty?
  abort 'Duplicate artifact paths' unless artifacts.uniq == artifacts
  abort 'Test object/dependency cleanup inventory is incomplete' unless
    test_objects.any? { |path| path.end_with?('.o') } &&
    test_objects.any? { |path| path.end_with?('.d') } &&
    test_objects.any? { |path| path.start_with?('build/sanitize/tests/') }
  puts "Cleanup contract checked: #{artifacts.length} explicit binary/debug/object/dependency paths; no deletion"
when ['--preview']
  puts 'Preview only. App bundle, asset symlinks, legacy root tests, saves and editor files are preserved.'
  artifacts.each { |path| puts "#{File.exist?(path) || File.symlink?(path) ? 'present' : 'absent'} #{path}" }
when ['--execute']
  artifacts.each do |path|
    if File.symlink?(path)
      File.unlink(path)
    elsif File.directory?(path)
      FileUtils.remove_entry_secure(path)
    elsif File.file?(path)
      File.unlink(path)
    end
  end
else
  abort 'Usage: ruby scripts/clean_artifacts.rb --check|--preview|--execute'
end
