cpp_args = ['-std=c++23', '-I' + src]
common = ['-O3', '-w', '-fsigned-char']
host_args = common
if native == 'x64-linux'
  host_args += '-march=x86-64'
endif
dep_args = ['-MMD', '-MF', '@DEPFILE@', '-MT', '@OUTPUT@']
compile_args = [dep_args, '@INPUT@', '-o', '@OUTPUT@']
build_env = environment({'FTLC_NOCACHE': '1'})

if bootstrap
  tool_cc = [cxx, '-O0', '-w', '-Wno-narrowing', '-fsigned-char', defines[native]]
else
  tool_cc = [seed, host_args]
endif
mkembed = custom_target('mkembed', output: 'mkembed', input: embed_src,
  command: [tool_cc, cpp_args, compile_args], depfile: 'mkembed.d', env: build_env)

needed = targets
if machine != native and machine not in needed
  needed += machine
endif
if bootstrap
  needed = [native] + needed
endif
images = {}
backend_args = {}
foreach t : needed
  if t in images
    continue
  endif
  work = meson.current_build_dir() / t
  args = [cpp_args, defines[t], '-I' + work]
  backend_args += {t: args}
  embed = custom_target('embed-' + t, build_subdir: t,
    output: ['runtime_embed.cpp', 'ftlc_src_digest.h'], depfile: 'embed-' + t + '.d',
    command: [helper, 'embed', mkembed, src, t, '@OUTPUT0@', '@DEPFILE@'])
  mkimage = custom_target('mkimage-' + t, build_subdir: t, output: 'mkimage',
    input: image_src, depends: embed, depfile: 'mkimage-' + t + '.d',
    command: [tool_cc, args, compile_args], env: build_env)
  image = custom_target('image-' + t, build_subdir: t,
    output: ['libimage.bin', 'libimage_embed.cpp', 'libimage_embed_literal.inc'],
    command: [helper, 'image', mkimage, ftlc, '@OUTPUT0@', '@OUTPUT1@'])
  images += {t: [embed, image]}

  if bootstrap and t == native
    stage = custom_target('ftlc-stage0', output: 'stage0', input: unity_src,
      command: [tool_cc, cpp_args, '-I' + work, compile_args],
      depends: images[t], depfile: 'stage0.d')
    foreach step : ['stage1', 'stage2', 'stage3']
      stage = custom_target('ftlc-' + step, build_subdir: step, output: 'ftlc',
        input: unity_src, depends: images[t], depfile: step + '.d',
        command: [stage, host_args, args, compile_args], env: build_env)
      if step == 'stage2'
        second = stage
      endif
    endforeach
    seed = custom_target('ftlc-bootstrap', output: 'ftlc', input: [second, stage],
      command: [helper, 'verify', '@INPUT@', '@OUTPUT@'])
    tool_cc = [seed, host_args]
  endif
endforeach

compiler = seed
if machine != native
  compiler = custom_target('ftlc-cross', output: 'ftlc-cross', input: unity_src,
    depends: images[machine], depfile: 'cross.d',
    command: [seed, host_args, backend_args[machine], compile_args], env: build_env)
endif
