#include <GL/freeglut.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdlib>
#include <ctime>
#include "room.h"
#include "decor.h"
#include "common.h"
#include "fish.h"
#include "environment.h"
#include "water.h"
#include "particles.h"

// ---------- Camera limits ----------
const float MIN_CAM_DIST    = 5.0f;
const float MAX_CAM_DIST    = 22.0f;
const float MIN_CAM_ANGLE_X = -10.0f;
const float MAX_CAM_ANGLE_X = 60.0f;
const float START_CAM_DIST  = 18.0f;

// ---------- Camera state ----------
float cameraAngleX   = 20.0f;
float cameraAngleY   = 45.0f;
float cameraDistance = START_CAM_DIST;

// Preset camera: when active, the camera eases toward the preset.
// Any mouse drag, wheel or +/- key cancels it.
bool  presetActive = false;
float presetAX = 20.0f, presetAY = 45.0f, presetD = START_CAM_DIST;

struct CamPreset { float ax, ay, d; };
const CamPreset PRESETS[7] = {
    { 12.0f,   0.0f, 18.0f},   // 1 front
    { 12.0f, -90.0f, 18.0f},   // 2 left
    { 12.0f,  90.0f, 18.0f},   // 3 right
    { 18.0f,  35.0f, 18.0f},   // 4 three-quarter
    { 60.0f,   0.0f, 18.0f},   // 5 top
    { 15.0f,  25.0f, 22.0f},   // 6 full room
    {  8.0f,   0.0f,  7.0f}    // 7 close-up
};

void applyPreset(int i) {
    presetAX = PRESETS[i].ax;
    presetAY = PRESETS[i].ay;
    presetD  = PRESETS[i].d;
    presetActive = true;
}

int lastTime = 0;
int lastMouseX = 0;
int lastMouseY = 0;
bool isDraggingCamera = false;

std::vector<Fish> schoolOfFish;

void initFish() {
    // Tank photo set: blue tang, banner fish, yellow tang, clownfish x3,
    // purple dottyback, blue damsel, black-white striped fish
    schoolOfFish.push_back(Fish(-6, 6.0f,  1, 0.80f, speciesBlueTang()));
    schoolOfFish.push_back(Fish(-2, 7.5f, -2, 0.75f, speciesMoorishIdol()));
    schoolOfFish.push_back(Fish( 5, 6.5f, -1, 0.70f, speciesYellowTang()));
    schoolOfFish.push_back(Fish(-5, 4.0f,  3, 0.60f, speciesClownfish()));
    schoolOfFish.push_back(Fish(-4, 3.2f,  4, 0.40f, speciesClownfish()));
    schoolOfFish.push_back(Fish( 2, 4.5f,  4, 0.60f, speciesClownfish()));
    schoolOfFish.push_back(Fish(-1, 3.0f, -5, 0.50f, speciesPurpleFairy()));
    schoolOfFish.push_back(Fish( 4, 5.5f, -4, 0.55f, speciesBlueDamsel()));
    schoolOfFish.push_back(Fish( 7, 7.0f,  0, 0.60f, speciesBlackWhiteStriped()));
}

void initGL() {
    glClearColor(0.05f, 0.15f, 0.3f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glShadeModel(GL_SMOOTH);

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);

    GLfloat lightAmbient[]  = { 0.3f, 0.4f, 0.5f, 1.0f };
    GLfloat lightDiffuse[]  = { 1.0f, 1.0f, 1.0f, 1.0f };
    GLfloat lightSpecular[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glLightfv(GL_LIGHT0, GL_AMBIENT, lightAmbient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lightDiffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, lightSpecular);

    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);

    glEnable(GL_FOG);
    GLfloat fogColor[] = { 0.05f, 0.15f, 0.3f, 1.0f };
    glFogfv(GL_FOG_COLOR, fogColor);
    glFogf(GL_FOG_MODE, GL_EXP2);
    glFogf(GL_FOG_DENSITY, 0.02f);
}

void drawGlassTank() {
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT |
                 GL_DEPTH_BUFFER_BIT | GL_LINE_BIT);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    const float hw = TANK_WIDTH / 2.0f, hd = TANK_DEPTH / 2.0f, H = TANK_HEIGHT;

    // Glass panels: light and transparent
    glColor4f(0.55f, 0.80f, 1.0f, 0.16f);
    glBegin(GL_QUADS);
    glVertex3f(-hw, 0, -hd); glVertex3f( hw, 0, -hd); glVertex3f( hw, H, -hd); glVertex3f(-hw, H, -hd);
    glVertex3f(-hw, 0,  hd); glVertex3f(-hw, 0, -hd); glVertex3f(-hw, H, -hd); glVertex3f(-hw, H,  hd);
    glVertex3f( hw, 0, -hd); glVertex3f( hw, 0,  hd); glVertex3f( hw, H,  hd); glVertex3f( hw, H, -hd);
    glVertex3f( hw, 0,  hd); glVertex3f(-hw, 0,  hd); glVertex3f(-hw, H,  hd); glVertex3f( hw, H,  hd);
    glEnd();

    // Edges
    const float C[8][3] = {
        {-hw, 0, -hd}, { hw, 0, -hd}, { hw, 0,  hd}, {-hw, 0,  hd},
        {-hw, H, -hd}, { hw, H, -hd}, { hw, H,  hd}, {-hw, H,  hd}
    };
    const int E[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7}
    };
    glColor4f(0.75f, 0.92f, 1.0f, 0.55f);
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    for (int e = 0; e < 12; e++) {
        glVertex3fv(C[E[e][0]]);
        glVertex3fv(C[E[e][1]]);
    }
    glEnd();

    glPopAttrib();
}

void display() {
    // Background, fog and light all blend between day and night
    GLfloat bg[4] = {
        mixf(0.01f, 0.05f, dayFactor),
        mixf(0.02f, 0.15f, dayFactor),
        mixf(0.06f, 0.30f, dayFactor),
        1.0f
    };
    glClearColor(bg[0], bg[1], bg[2], bg[3]);
    glFogfv(GL_FOG_COLOR, bg);

    GLfloat amb[4] = {
        mixf(0.12f, 0.30f, dayFactor),
        mixf(0.16f, 0.40f, dayFactor),
        mixf(0.26f, 0.50f, dayFactor),
        1.0f
    };
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb);

    GLfloat dif[4] = {
        mixf(0.45f, 1.00f, dayFactor),
        mixf(0.50f, 1.00f, dayFactor),
        mixf(0.65f, 1.00f, dayFactor),
        1.0f
    };
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glLoadIdentity();

    float camRadX = cameraAngleX * (float)M_PI / 180.0f;
    float camRadY = cameraAngleY * (float)M_PI / 180.0f;
    float camX = AQ_X + cameraDistance * std::cos(camRadX) * std::sin(camRadY);
    float camY = cameraDistance * std::sin(camRadX) + (TANK_HEIGHT / 2.0f);
    float camZ = AQ_Z + cameraDistance * std::cos(camRadX) * std::cos(camRadY);

    gluLookAt(camX, camY, camZ, AQ_X, TANK_HEIGHT / 2.0f, AQ_Z, 0.0, 1.0, 0.0);

    GLfloat lightPos[] = { AQ_X, TANK_HEIGHT + 10.0f, AQ_Z, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);

    // 0) Room, drawn without lighting or fog
    drawRoomBackdrop();

    // 1) Aquarium contents (opaque)
    glPushMatrix();
    glTranslatef(AQ_X, 0.0f, AQ_Z);

    glDepthMask(GL_TRUE);
    drawSandBottom();
    drawRocks();
    drawDecor();          // starfish, shells, shipwreck, coral
    drawPlants();
    for (auto& fish : schoolOfFish) fish.draw();

    // 2) Transparent contents, depth not written
    glDepthMask(GL_FALSE);
    drawBubbles();
    drawWaterSurface();     // restores depth mask on exit
    drawLightRays();
    drawParticles();
    drawGlassTank();

    glPopMatrix();

    glDepthMask(GL_TRUE);
    glutSwapBuffers();
}

void update(int) {
    int currentTime = glutGet(GLUT_ELAPSED_TIME);
    float dt = std::min((currentTime - lastTime) / 1000.0f, 0.05f);
    lastTime = currentTime;

    // Smooth day/night transition (about 0.7 s to fully change)
    float dayTarget = isNight ? 0.0f : 1.0f;
    dayFactor = mixf(dayFactor, dayTarget, std::min(1.5f * dt, 1.0f));

    // Smooth preset camera
    if (presetActive) {
        float k = std::min(4.0f * dt, 1.0f);
        cameraAngleX   = mixf(cameraAngleX, presetAX, k);
        cameraAngleY   = mixf(cameraAngleY, presetAY, k);
        cameraDistance = mixf(cameraDistance, presetD, k);
    }

    if (!isPaused) {
        globalTime += dt;
        for (auto& fish : schoolOfFish) fish.update(dt);
        updateBubbles(dt);
        updateParticles(dt);
    }

    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

void keyboard(unsigned char key, int, int) {
    switch (key) {
        case 27: exit(0); break;
        case ' ': isPaused = !isPaused; break;
        case 'n': case 'N': isNight = !isNight; break;
        case 'r': case 'R':
            presetActive = false;
            cameraAngleX = 20.0f; cameraAngleY = 45.0f; cameraDistance = START_CAM_DIST;
            break;
        case '=': case '+':
            presetActive = false;
            cameraDistance = std::max(cameraDistance - 1.0f, MIN_CAM_DIST);
            break;
        case '-': case '_':
            presetActive = false;
            cameraDistance = std::min(cameraDistance + 1.0f, MAX_CAM_DIST);
            break;
        case '1': applyPreset(0); break;
        case '2': applyPreset(1); break;
        case '3': applyPreset(2); break;
        case '4': applyPreset(3); break;
        case '5': applyPreset(4); break;
        case '6': applyPreset(5); break;
        case '7': applyPreset(6); break;
    }
    glutPostRedisplay();
}

void mouseButton(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON) {
        isDraggingCamera = (state == GLUT_DOWN);
        lastMouseX = x;
        lastMouseY = y;
        if (state == GLUT_DOWN) presetActive = false;
    }
    glutPostRedisplay();
}

void mouseWheel(int wheel, int direction, int x, int y) {
    presetActive = false;
    if (direction > 0) cameraDistance = std::max(cameraDistance - 1.0f, MIN_CAM_DIST);
    else               cameraDistance = std::min(cameraDistance + 1.0f, MAX_CAM_DIST);
    glutPostRedisplay();
}

void mouseMotion(int x, int y) {
    if (!isDraggingCamera) return;

    // Horizontal drag: unlimited orbit, so the camera can go all the way round
    cameraAngleY += (x - lastMouseX) * 0.35f;
    cameraAngleX = std::max(MIN_CAM_ANGLE_X,
                   std::min(cameraAngleX + (y - lastMouseY) * 0.35f, MAX_CAM_ANGLE_X));
    lastMouseX = x;
    lastMouseY = y;
    glutPostRedisplay();
}

void specialKeys(int key, int, int) {
    presetActive = false;
    switch (key) {
        case GLUT_KEY_UP:    cameraAngleX = std::min(cameraAngleX + 2.0f, MAX_CAM_ANGLE_X); break;
        case GLUT_KEY_DOWN:  cameraAngleX = std::max(cameraAngleX - 2.0f, MIN_CAM_ANGLE_X); break;
        case GLUT_KEY_LEFT:  cameraAngleY -= 2.0f; break;
        case GLUT_KEY_RIGHT: cameraAngleY += 2.0f; break;
    }
    glutPostRedisplay();
}

void reshape(int w, int h) {
    if (h == 0) h = 1;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0f, (float)w / (float)h, 1.0f, 100.0f);
    glMatrixMode(GL_MODELVIEW);
}

int main(int argc, char** argv) {
    srand(static_cast<unsigned>(time(0)));
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_MULTISAMPLE);
    glutInitWindowSize(1024, 768);
    glutInitWindowPosition(100, 100);
    glutCreateWindow("AquaLife: 3D Aquarium");

    initGL();
    initEnvironment();
    initFish();
    initParticles();
    lastTime = glutGet(GLUT_ELAPSED_TIME);

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutMouseFunc(mouseButton);
    glutMouseWheelFunc(mouseWheel);
    glutMotionFunc(mouseMotion);
    glutTimerFunc(16, update, 0);
    glutMainLoop();
    return 0;
}