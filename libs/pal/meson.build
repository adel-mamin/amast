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

libpal_ext_dep = []

if pal_backend == 'stubs'
    subdir('stubs')
elif pal_backend == 'posix'
    subdir('posix')
elif pal_backend == 'win'
    subdir('win')
elif pal_backend == 'freertos'
    subdir('freertos')
elif pal_backend == 'libuv'
    subdir('libuv')
endif

if unit_test and pal_backend != 'stubs'
    e = executable(
        'pal',
        ['test.c'],
        dependencies : [
            libpal_dep,
            libassert_dep,
        ],
        include_directories: inc
    )
    test('pal', e)

    if pal_backend == 'posix' or pal_backend == 'libuv'
        e = executable(
            'pal_small',
            ['test.c', pal_src, pal_backend / 'assert.c'],
            c_args: [
                '-DAM_TASK_NUM_MAX=8',
                '-DAM_PRIO_MAX=63',
                '-DAM_ASSERT_FAILURE_ENABLED=1',
                pal_backend == 'libuv' ? ['-std=gnu11'] : [],
            ],
            dependencies: libpal_ext_dep,
            include_directories: inc
        )
        test('pal_small', e)
    endif
endif
