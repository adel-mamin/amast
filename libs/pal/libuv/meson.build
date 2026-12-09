#
# The MIT License (MIT)
#
# Copyright (c) Adel Mamin
#
# Source: https://github.com/adel-mamin/amast
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

pal_src = [files('pal.c')]

libuv_proj = subproject(
    'libuv',
    default_options: [
        'warning_level=0',
        'build_benchmarks=false',
        'build_tests=false',
    ],
)

libpal_ext_dep += [
    libuv_proj.get_variable('libuv_dep'),
    dependency('threads', required: true),
]

libpal = library(
    'pal',
    [pal_src],
    c_args: [
        '-std=gnu11',  # https://github.com/libuv/libuv/issues/1160
    ],
    include_directories: inc,
    dependencies: [libpal_ext_dep],
)

libpal_dep = declare_dependency(
    link_with: libpal,
    include_directories: inc,
    dependencies: [libpal_ext_dep],
)

libassert = library(
    'assert',
    ['assert.c'],
    c_args: ['-DAM_ASSERT_FAILURE_ENABLED=1'],
    dependencies: [libcommon_dep, libpal_dep],
)
libassert_dep = declare_dependency(link_with: libassert)
