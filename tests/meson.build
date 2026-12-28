test_env = environment({'FLUA_BUILD_DIR': out, 'PYTHONDONTWRITEBYTECODE': '1'})
if native not in targets
  foreach t : targets
    test('compile-' + t, compilers[t],
         args: ['build', '-e', 'print(42)', '-o', meson.current_build_dir() / ('hello-' + t)])
  endforeach
  subdir_done()
endif

foreach suite : ['cmodules', 'flua', 'install', 'modules', 'reports', 'streams']
  test(suite, python, args: ['-m', 'unittest', 'discover', '-s', 'tests', '-p', 'test_' + suite + '.py', '-v'],
       workdir: root, env: test_env, depends: [drivers, reference], timeout: 600)
endforeach
if get_option('internal')
  test('internal', python, args: [files('upstream.py'), '--internal', '--soft', 'code', 'api', 'memerr'],
       workdir: root, env: test_env, depends: drivers, timeout: 300)
endif
if get_option('extended_tests')
  test('differential', python, args: files('differential.py'), suite: 'extended',
       workdir: root, env: test_env, depends: [drivers, reference], timeout: 1800)
  test('generated', python, args: [files('generated.py'), '--cases', '100', '--both'],
       suite: 'extended', workdir: root, env: test_env, depends: [drivers, reference], timeout: 900)
endif
