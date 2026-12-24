#pragma once

#include <cstdlib>

// 跨平台 GLUT 头：
//   macOS  -> <GLUT/glut.h>
//   Windows/Linux -> 优先 <GL/glut.h>（freeglut），否则 <GLUT.H>（课程自带）
#if defined(__APPLE__)
#  include <GLUT/glut.h>
#else
#  if defined(__has_include)
#    if __has_include(<GL/glut.h>)
#      include <GL/glut.h>
#    elif __has_include(<GLUT.H>)
#      include <GLUT.H>
#    elif __has_include(<glut.h>)
#      include <glut.h>
#    else
#      include <GL/glut.h>
#    endif
#  else
#    include <GL/glut.h>
#  endif
#endif
