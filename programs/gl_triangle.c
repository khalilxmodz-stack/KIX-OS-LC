#include "kixgl.h"

void _start(const KixProgramAPI* api) {
    KixGLContext gl;
    if (!kixglInit(&gl, api, "KIXGL - 3D Triangle Lab")) {
        if (api && api->puts) api->puts("KIXGL: could not create the software 3D context.\n");
        return;
    }

    glEnable(&gl, GL_DEPTH_TEST);
    int angle = 0;
    int tilt = 18;
    api->puts("KIXGL: software OpenGL-style pipeline ready.\n");
    api->puts("KIXGL: GL_TRIANGLES + perspective + depth buffer.\n");
    api->puts("Controls: arrows rotate, ESC exits.\n");

    for (;;) {
        int key;
        while ((key = api->gui_poll_key(gl.window)) != -1) {
            if (key == 27) {
                kixglShutdown(&gl);
                api->puts("KIXGL_DONE\n");
                return;
            }
            if (key == KIX_KEY_LEFT) angle -= 7;
            else if (key == KIX_KEY_RIGHT) angle += 7;
            else if (key == KIX_KEY_UP) tilt -= 5;
            else if (key == KIX_KEY_DOWN) tilt += 5;
            else if (key == 'r' || key == 'R') { angle = 0; tilt = 18; }
        }

        glClearColor(&gl, 0.025, 0.055, 0.10);
        glClear(&gl, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glLoadIdentity(&gl);
        glRotatef(&gl, angle, 0, 1, 0);
        glRotatef(&gl, tilt, 1, 0, 0);

        glBegin(&gl, GL_TRIANGLES);
        glColor3ub(&gl, 70, 205, 255);
        glVertex3f(&gl, 0.0, 0.95, 0.0);
        glColor3ub(&gl, 45, 135, 230);
        glVertex3f(&gl, -0.85, -0.65, 0.55);
        glColor3ub(&gl, 130, 235, 190);
        glVertex3f(&gl, 0.85, -0.65, 0.55);

        glColor3ub(&gl, 255, 170, 70);
        glVertex3f(&gl, 0.0, 0.95, 0.0);
        glColor3ub(&gl, 210, 90, 100);
        glVertex3f(&gl, 0.85, -0.65, 0.55);
        glColor3ub(&gl, 180, 115, 240);
        glVertex3f(&gl, 0.0, -0.55, -0.75);

        glColor3ub(&gl, 70, 215, 155);
        glVertex3f(&gl, 0.0, 0.95, 0.0);
        glColor3ub(&gl, 80, 140, 245);
        glVertex3f(&gl, 0.0, -0.55, -0.75);
        glColor3ub(&gl, 80, 170, 210);
        glVertex3f(&gl, -0.85, -0.65, 0.55);

        glColor3ub(&gl, 220, 225, 245);
        glVertex3f(&gl, -0.85, -0.65, 0.55);
        glColor3ub(&gl, 150, 180, 225);
        glVertex3f(&gl, 0.0, -0.55, -0.75);
        glColor3ub(&gl, 100, 230, 220);
        glVertex3f(&gl, 0.85, -0.65, 0.55);
        glEnd(&gl);

        if (!glFlush(&gl)) {
            api->puts("KIXGL_RENDER_FAIL\n");
            kixglShutdown(&gl);
            return;
        }
        if (gl.frames == 1) api->puts("KIXGL_TRIANGLE_PASS\n");
        angle += 1;
    }
}
