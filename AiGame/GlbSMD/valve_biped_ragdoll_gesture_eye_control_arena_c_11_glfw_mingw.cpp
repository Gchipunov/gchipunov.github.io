/**
 * VALVE BIPED // 3RD-PERSON PROCEDURAL RAGDOLL GESTURE & EYE-CONTROL ARENA
 * Target: C++11, GLFW3, OpenGL (glu32/opengl32), Win32 Webcam (vfw32) on MinGW Windows 10
 *
 * Compile with MinGW-w64 (MSYS2 / Windows 10):
 *   g++ -std=c++11 -O2 valve_biped_arena.cpp -o valve_biped_arena.exe -lglfw3 -lopengl32 -lglu32 -lgdi32 -lvfw32 -lwinmm
 *
 * Controls:
 *   - Camera / Swipe Strikes: Hold Left Mouse & drag to look; fast swipe triggers Left Jab / Right Hook / Palm Blast
 *   - Movement (FPS / Eye Gaze): W/A/S/D or Arrow Keys, OR toggle Webcam Eye-Gaze + Hand Gesture Tracking [C]
 *   - Combat Strikes: [Q] Left Jab | [E] Right Hook | [F] Palm Blast | [SPACE] Dual-Forearm Guard | [R] Reset Fight
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <vfw.h>
#include <mmsystem.h>

#include <GLFW/glfw3.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>
#include <string>
#include <algorithm>
#include <iostream>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// 1. C++11 3D MATH & QUATERNION UTILITIES
// ============================================================================
struct Vec3 {
    float x, y, z;
    Vec3(float x_ = 0.0f, float y_ = 0.0f, float z_ = 0.0f) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& b) const { return Vec3(x + b.x, y + b.y, z + b.z); }
    Vec3 operator-(const Vec3& b) const { return Vec3(x - b.x, y - b.y, z - b.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
    Vec3 operator/(float s) const { return (std::fabs(s) > 1e-6f) ? Vec3(x / s, y / s, z / s) : Vec3(); }

    Vec3& operator+=(const Vec3& b) { x += b.x; y += b.y; z += b.z; return *this; }
    Vec3& operator-=(const Vec3& b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }

    float dot(const Vec3& b) const { return x * b.x + y * b.y + z * b.z; }
    Vec3 cross(const Vec3& b) const {
        return Vec3(y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x);
    }
    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(lengthSq()); }
    Vec3 normalized() const {
        float l = length();
        return (l > 1e-6f) ? (*this / l) : Vec3(0.0f, 0.0f, 1.0f);
    }
};

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

struct Quat {
    float x, y, z, w;
    Quat(float x_ = 0.0f, float y_ = 0.0f, float z_ = 0.0f, float w_ = 1.0f)
        : x(x_), y(y_), z(z_), w(w_) {}

    static Quat fromAxisAngle(const Vec3& axis, float rad) {
        Vec3 n = axis.normalized();
        float s = std::sin(rad * 0.5f);
        return Quat(n.x * s, n.y * s, n.z * s, std::cos(rad * 0.5f));
    }

    static Quat fromYaw(float yawRad) {
        return fromAxisAngle(Vec3(0.0f, 1.0f, 0.0f), yawRad);
    }

    Quat normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        return (l > 1e-6f) ? Quat(x / l, y / l, z / l, w / l) : Quat();
    }

    Vec3 rotate(const Vec3& v) const {
        Vec3 u(x, y, z);
        float s = w;
        return u * (2.0f * u.dot(v))
             + v * (s * s - u.dot(u))
             + u.cross(v) * (2.0f * s);
    }

    static Quat slerp(const Quat& a, const Quat& b, float t) {
        Quat q2 = b;
        float cosTheta = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (cosTheta < 0.0f) {
            q2 = Quat(-b.x, -b.y, -b.z, -b.w);
            cosTheta = -cosTheta;
        }
        if (cosTheta > 0.9995f) {
            return Quat(
                lerpf(a.x, q2.x, t),
                lerpf(a.y, q2.y, t),
                lerpf(a.z, q2.z, t),
                lerpf(a.w, q2.w, t)
            ).normalized();
        }
        float theta = std::acos(clampf(cosTheta, -1.0f, 1.0f));
        float sinTheta = std::sin(theta);
        float w1 = std::sin((1.0f - t) * theta) / sinTheta;
        float w2 = std::sin(t * theta) / sinTheta;
        return Quat(
            a.x * w1 + q2.x * w2,
            a.y * w1 + q2.y * w2,
            a.z * w1 + q2.z * w2,
            a.w * w1 + q2.w * w2
        ).normalized();
    }

    void toMatrix4x4(float m[16]) const {
        float xx = x * x, yy = y * y, zz = z * z;
        float xy = x * y, xz = x * z, yz = y * z;
        float wx = w * x, wy = w * y, wz = w * z;

        m[0] = 1.0f - 2.0f * (yy + zz); m[4] = 2.0f * (xy - wz);        m[8]  = 2.0f * (xz + wy);        m[12] = 0.0f;
        m[1] = 2.0f * (xy + wz);        m[5] = 1.0f - 2.0f * (xx + zz); m[9]  = 2.0f * (yz - wx);        m[13] = 0.0f;
        m[2] = 2.0f * (xz - wy);        m[6] = 2.0f * (yz + wx);        m[10] = 1.0f - 2.0f * (xx + yy); m[14] = 0.0f;
        m[3] = 0.0f;                    m[7] = 0.0f;                    m[11] = 0.0f;                    m[15] = 1.0f;
    }
};

// ============================================================================
// 2. RIGID BODY & CONSTRAINT PHYSICS ENGINE (CANNON-STYLE RAGDOLL SOLVER)
// ============================================================================
struct RigidBody {
    std::string boneName;
    Vec3 pos;
    Vec3 vel;
    Vec3 force;
    Vec3 halfExtents;
    Quat orientation;
    Vec3 angVel;
    float mass;
    float invMass;
    Vec3 baseColor;
    Vec3 accentColor;
    bool isHandOrChest;

    RigidBody(const std::string& name, const Vec3& p, const Vec3& he, float m,
              const Vec3& col, const Vec3& acc = Vec3(), bool highlight = false)
        : boneName(name), pos(p), halfExtents(he), mass(m),
          invMass(m > 0.0f ? 1.0f / m : 0.0f),
          baseColor(col), accentColor(acc), isHandOrChest(highlight) {}

    void applyImpulse(const Vec3& impulse) {
        if (invMass <= 0.0f) return;
        vel += impulse * invMass;
    }

    void applyForce(const Vec3& f) {
        if (invMass <= 0.0f) return;
        force += f;
    }

    void integrate(float dt, float gravityY) {
        if (invMass <= 0.0f) return;
        vel.y += gravityY * dt;
        vel += (force * invMass) * dt;
        vel *= std::pow(0.68f, dt); // Linear damping
        pos += vel * dt;

        // Angular velocity integration & damping
        float angSpeed = angVel.length();
        if (angSpeed > 1e-4f) {
            Quat dq = Quat::fromAxisAngle(angVel / angSpeed, angSpeed * dt);
            orientation = Quat(
                dq.w * orientation.x + dq.x * orientation.w + dq.y * orientation.z - dq.z * orientation.y,
                dq.w * orientation.y - dq.x * orientation.z + dq.y * orientation.w + dq.z * orientation.x,
                dq.w * orientation.z + dq.x * orientation.y - dq.y * orientation.x + dq.z * orientation.w,
                dq.w * orientation.w - dq.x * orientation.x - dq.y * orientation.y - dq.z * orientation.z
            ).normalized();
        }
        angVel *= std::pow(0.25f, dt);

        // Arena Floor Collision (y = 0)
        float minFootY = halfExtents.y * 0.92f;
        if (pos.y < minFootY) {
            pos.y = minFootY;
            if (vel.y < 0.0f) vel.y = -vel.y * 0.18f;
            vel.x *= 0.85f;
            vel.z *= 0.85f;
        }

        // Octagonal Arena Perimeter Wall Collision (R = 15.5)
        float radial = std::sqrt(pos.x * pos.x + pos.z * pos.z);
        if (radial > 15.2f) {
            float scale = 15.2f / radial;
            pos.x *= scale;
            pos.z *= scale;
        }

        force = Vec3(0.0f, 0.0f, 0.0f);
    }
};

struct BoneJointConstraint {
    RigidBody* bodyA;
    RigidBody* bodyB;
    Vec3 pivotA;
    Vec3 pivotB;
    float stiffness;
};

// ============================================================================
// 3. PROCEDURAL VALVEBIPED RAGDOLL FIGHTER (commonbones.qci HIERARCHY)
// ============================================================================
struct FighterPalette {
    Vec3 armor;
    Vec3 torso;
    Vec3 limb;
    Vec3 accent;
};

class ValveBipedRagdoll {
public:
    int id;
    std::string name;
    bool isPlayer;
    Vec3 spawnPos;
    FighterPalette palette;

    float hp;
    float maxHp;
    float knockdownTimer;
    float attackCooldown;
    float windupTimer;
    char activePunchHand; // 'L', 'R', 'B', or 0
    float punchProgress;
    float fingerCurlL;
    float fingerCurlR;
    float hitFlash;
    float walkCycle;
    float facingYaw;

    // ValveBiped.Bip01 11-Bone Physics Bodies
    RigidBody* pelvis;
    RigidBody* spine2;
    RigidBody* head1;
    RigidBody* rUpperArm;
    RigidBody* rForearm;
    RigidBody* rHand;
    RigidBody* lUpperArm;
    RigidBody* lForearm;
    RigidBody* lHand;
    RigidBody* rThigh;
    RigidBody* rCalf;
    RigidBody* rFoot;
    RigidBody* lThigh;
    RigidBody* lCalf;
    RigidBody* lFoot;

    std::vector<RigidBody*> bones;
    std::vector<BoneJointConstraint> joints;

    ValveBipedRagdoll(int fighterId, const std::string& fighterName, const Vec3& spawn,
                      const FighterPalette& pal, bool playerFlag)
        : id(fighterId), name(fighterName), isPlayer(playerFlag), spawnPos(spawn), palette(pal),
          hp(100.0f), maxHp(100.0f), knockdownTimer(0.0f), attackCooldown(0.0f),
          windupTimer(0.0f), activePunchHand(0), punchProgress(0.0f),
          fingerCurlL(0.3f), fingerCurlR(0.3f), hitFlash(0.0f),
          walkCycle(static_cast<float>(fighterId) * 1.7f),
          facingYaw(playerFlag ? static_cast<float>(M_PI) : 0.0f) {
        buildSkeleton();
    }

    ~ValveBipedRagdoll() {
        for (size_t i = 0; i < bones.size(); ++i) {
            delete bones[i];
        }
        bones.clear();
    }

    RigidBody* addBone(const std::string& qciName, const Vec3& pos, const Vec3& he, float mass,
                       const Vec3& col, bool highlight = false) {
        RigidBody* b = new RigidBody(qciName, pos, he, mass, col, palette.accent, highlight);
        bones.push_back(b);
        return b;
    }

    void linkJoint(RigidBody* a, RigidBody* b, const Vec3& pA, const Vec3& pB, float stiff = 0.85f) {
        BoneJointConstraint c;
        c.bodyA = a;
        c.bodyB = b;
        c.pivotA = pA;
        c.pivotB = pB;
        c.stiffness = stiff;
        joints.push_back(c);
    }

    void buildSkeleton() {
        float sx = spawnPos.x;
        float sz = spawnPos.z;

        // Core Spine Chain: ValveBiped.Bip01_Pelvis -> Spine2 -> Head1
        pelvis = addBone("ValveBiped.Bip01_Pelvis", Vec3(sx, 1.95f, sz), Vec3(0.30f, 0.18f, 0.20f), 16.0f, palette.armor);
        spine2 = addBone("ValveBiped.Bip01_Spine2", Vec3(sx, 2.55f, sz), Vec3(0.34f, 0.32f, 0.22f), 20.0f, palette.torso, true);
        head1  = addBone("ValveBiped.Bip01_Head1",  Vec3(sx, 3.18f, sz), Vec3(0.21f, 0.23f, 0.21f), 7.0f,  palette.limb);

        linkJoint(pelvis, spine2, Vec3(0.0f, 0.20f, 0.0f), Vec3(0.0f, -0.34f, 0.0f), 0.92f);
        linkJoint(spine2, head1,  Vec3(0.0f, 0.36f, 0.0f), Vec3(0.0f, -0.25f, 0.0f), 0.90f);

        // Right Arm Chain: R_UpperArm -> R_Forearm -> R_Hand
        rUpperArm = addBone("ValveBiped.Bip01_R_UpperArm", Vec3(sx - 0.52f, 2.65f, sz), Vec3(0.12f, 0.26f, 0.12f), 5.0f, palette.armor);
        rForearm  = addBone("ValveBiped.Bip01_R_Forearm",  Vec3(sx - 0.52f, 2.12f, sz), Vec3(0.11f, 0.25f, 0.11f), 4.0f, palette.limb);
        rHand     = addBone("ValveBiped.Bip01_R_Hand",     Vec3(sx - 0.52f, 1.75f, sz), Vec3(0.12f, 0.12f, 0.12f), 3.5f, palette.accent, true);

        linkJoint(spine2,    rUpperArm, Vec3(-0.42f, 0.24f, 0.0f), Vec3(0.0f,  0.26f, 0.0f), 0.88f);
        linkJoint(rUpperArm, rForearm,  Vec3(0.0f,  -0.27f, 0.0f), Vec3(0.0f,  0.25f, 0.0f), 0.88f);
        linkJoint(rForearm,  rHand,     Vec3(0.0f,  -0.26f, 0.0f), Vec3(0.0f,  0.12f, 0.0f), 0.92f);

        // Left Arm Chain: L_UpperArm -> L_Forearm -> L_Hand
        lUpperArm = addBone("ValveBiped.Bip01_L_UpperArm", Vec3(sx + 0.52f, 2.65f, sz), Vec3(0.12f, 0.26f, 0.12f), 5.0f, palette.armor);
        lForearm  = addBone("ValveBiped.Bip01_L_Forearm",  Vec3(sx + 0.52f, 2.12f, sz), Vec3(0.11f, 0.25f, 0.11f), 4.0f, palette.limb);
        lHand     = addBone("ValveBiped.Bip01_L_Hand",     Vec3(sx + 0.52f, 1.75f, sz), Vec3(0.12f, 0.12f, 0.12f), 3.5f, palette.accent, true);

        linkJoint(spine2,    lUpperArm, Vec3(0.42f,  0.24f, 0.0f), Vec3(0.0f,  0.26f, 0.0f), 0.88f);
        linkJoint(lUpperArm, lForearm,  Vec3(0.0f,  -0.27f, 0.0f), Vec3(0.0f,  0.25f, 0.0f), 0.88f);
        linkJoint(lForearm,  lHand,     Vec3(0.0f,  -0.26f, 0.0f), Vec3(0.0f,  0.12f, 0.0f), 0.92f);

        // Right Leg Chain: R_Thigh -> R_Calf -> R_Foot
        rThigh = addBone("ValveBiped.Bip01_R_Thigh", Vec3(sx - 0.19f, 1.42f, sz),        Vec3(0.14f, 0.34f, 0.14f), 8.0f, palette.armor);
        rCalf  = addBone("ValveBiped.Bip01_R_Calf",  Vec3(sx - 0.19f, 0.72f, sz),        Vec3(0.12f, 0.34f, 0.12f), 6.0f, palette.limb);
        rFoot  = addBone("ValveBiped.Bip01_R_Foot",  Vec3(sx - 0.19f, 0.22f, sz + 0.08f), Vec3(0.13f, 0.10f, 0.22f), 4.0f, palette.armor);

        linkJoint(pelvis, rThigh, Vec3(-0.19f, -0.18f, 0.0f), Vec3(0.0f, 0.34f,  0.0f), 0.90f);
        linkJoint(rThigh, rCalf,  Vec3(0.0f,   -0.35f, 0.0f), Vec3(0.0f, 0.34f,  0.0f), 0.90f);
        linkJoint(rCalf,  rFoot,  Vec3(0.0f,   -0.34f, 0.0f), Vec3(0.0f, 0.10f, -0.06f), 0.92f);

        // Left Leg Chain: L_Thigh -> L_Calf -> L_Foot
        lThigh = addBone("ValveBiped.Bip01_L_Thigh", Vec3(sx + 0.19f, 1.42f, sz),        Vec3(0.14f, 0.34f, 0.14f), 8.0f, palette.armor);
        lCalf  = addBone("ValveBiped.Bip01_L_Calf",  Vec3(sx + 0.19f, 0.72f, sz),        Vec3(0.12f, 0.34f, 0.12f), 6.0f, palette.limb);
        lFoot  = addBone("ValveBiped.Bip01_L_Foot",  Vec3(sx + 0.19f, 0.22f, sz + 0.08f), Vec3(0.13f, 0.10f, 0.22f), 4.0f, palette.armor);

        linkJoint(pelvis, lThigh, Vec3(0.19f, -0.18f, 0.0f), Vec3(0.0f, 0.34f,  0.0f), 0.90f);
        linkJoint(lThigh, lCalf,  Vec3(0.0f,  -0.35f, 0.0f), Vec3(0.0f, 0.34f,  0.0f), 0.90f);
        linkJoint(lCalf,  lFoot,  Vec3(0.0f,  -0.34f, 0.0f), Vec3(0.0f, 0.10f, -0.06f), 0.92f);
    }

    void solveConstraints(int iterations = 6) {
        for (int it = 0; it < iterations; ++it) {
            for (size_t i = 0; i < joints.size(); ++i) {
                BoneJointConstraint& j = joints[i];
                Vec3 worldA = j.bodyA->pos + j.bodyA->orientation.rotate(j.pivotA);
                Vec3 worldB = j.bodyB->pos + j.bodyB->orientation.rotate(j.pivotB);
                Vec3 delta = worldB - worldA;
                float totalInvMass = j.bodyA->invMass + j.bodyB->invMass;
                if (totalInvMass <= 1e-6f) continue;

                Vec3 corr = delta * (j.stiffness / totalInvMass);
                j.bodyA->pos += corr * j.bodyA->invMass;
                j.bodyB->pos -= corr * j.bodyB->invMass;

                // Share velocity across joint for smooth ragdoll swing
                Vec3 relVel = j.bodyB->vel - j.bodyA->vel;
                Vec3 vCorr = relVel * (0.14f / totalInvMass);
                j.bodyA->vel += vCorr * j.bodyA->invMass;
                j.bodyB->vel -= vCorr * j.bodyB->invMass;
            }
        }
    }

    Vec3 getPosition() const {
        return pelvis->pos;
    }

    void applyRagdollImpulse(const Vec3& impulse, const Vec3& hitPos, float damage, float stunSec) {
        hp = std::max(0.0f, hp - damage);
        hitFlash = 0.24f;
        if (stunSec > 0.0f) {
            knockdownTimer = std::max(knockdownTimer, stunSec);
        }
        for (size_t i = 0; i < bones.size(); ++i) {
            float dist = (bones[i]->pos - hitPos).length();
            float falloff = clampf(1.35f - dist * 0.45f, 0.25f, 1.35f);
            bones[i]->applyImpulse(impulse * falloff);
            bones[i]->angVel += Vec3(
                ((std::rand() % 100) / 50.0f - 1.0f) * 3.5f,
                ((std::rand() % 100) / 50.0f - 1.0f) * 3.5f,
                ((std::rand() % 100) / 50.0f - 1.0f) * 3.5f
            );
        }
    }

    void triggerPlayerStrike(char type, float yaw) {
        if (!isPlayer || hp <= 0.0f) return;
        Vec3 forward(-std::sin(yaw), 0.0f, -std::cos(yaw));
        Vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw));

        if (type == 'L') {
            activePunchHand = 'L';
            punchProgress = 0.28f;
            fingerCurlL = 1.0f;
            Vec3 thrust = forward * 155.0f + right * 16.0f + Vec3(0.0f, 34.0f, 0.0f);
            lHand->applyImpulse(thrust);
            lForearm->applyImpulse(thrust * 0.65f);
        } else if (type == 'R') {
            activePunchHand = 'R';
            punchProgress = 0.32f;
            fingerCurlR = 1.0f;
            Vec3 thrust = forward * 185.0f - right * 28.0f + Vec3(0.0f, 44.0f, 0.0f);
            rHand->applyImpulse(thrust);
            rForearm->applyImpulse(thrust * 0.65f);
        } else if (type == 'B') {
            activePunchHand = 'B';
            punchProgress = 0.34f;
            fingerCurlL = 0.0f;
            fingerCurlR = 0.0f;
            Vec3 thrust = forward * 145.0f + Vec3(0.0f, 38.0f, 0.0f);
            lHand->applyImpulse(thrust);
            rHand->applyImpulse(thrust);
        }
    }
};

// ============================================================================
// 4. GLOBAL GAME STATE, SHOCKWAVES, & WIN32 WEBCAM GESTURE/EYE TRACKER
// ============================================================================
struct ShockwaveRing {
    Vec3 pos;
    Vec3 dir;
    Vec3 color;
    float radius;
    float life;
};

struct SwipeTrailPoint {
    float x, y;
    float life;
};

struct WebcamTracker {
    HWND hCapWnd;
    bool active;
    int width;
    int height;
    std::vector<unsigned char> prevFrame;
    float eyeGazeX;
    float eyeGazeY;
    float handMotionL;
    float handMotionR;
    int skinPixelsL;
    int skinPixelsR;
    std::string statusLabel;

    WebcamTracker()
        : hCapWnd(NULL), active(false), width(160), height(120),
          eyeGazeX(0.0f), eyeGazeY(0.0f), handMotionL(0.0f), handMotionR(0.0f),
          skinPixelsL(0), skinPixelsR(0), statusLabel("OFF") {}

    bool start() {
        if (active) return true;
        hCapWnd = capCreateCaptureWindowA(
            "ValveBipedSensorCam",
            WS_CHILD,
            0, 0, width, height,
            GetDesktopWindow(), 0
        );
        if (!hCapWnd) return false;
        if (!capDriverConnect(hCapWnd, 0)) {
            DestroyWindow(hCapWnd);
            hCapWnd = NULL;
            return false;
        }
        CAPTUREPARMS capParms;
        capCaptureGetSetup(hCapWnd, &capParms, sizeof(CAPTUREPARMS));
        capParms.fYield = TRUE;
        capParms.fAbortLeftMouse = FALSE;
        capParms.fAbortRightMouse = FALSE;
        capCaptureSetSetup(hCapWnd, &capParms, sizeof(CAPTUREPARMS));

        capSetUserData(hCapWnd, reinterpret_cast<LONG_PTR>(this));
        capSetCallbackOnFrame(hCapWnd, frameCallback);
        prevFrame.assign(width * height * 3, 0);
        active = true;
        statusLabel = "LIVE";
        return true;
    }

    void stop() {
        if (!active) return;
        if (hCapWnd) {
            capSetCallbackOnFrame(hCapWnd, NULL);
            capDriverDisconnect(hCapWnd);
            DestroyWindow(hCapWnd);
            hCapWnd = NULL;
        }
        active = false;
        eyeGazeX = 0.0f;
        eyeGazeY = 0.0f;
        statusLabel = "OFF";
    }

    void pollFrame() {
        if (active && hCapWnd) {
            capGrabFrameNoStop(hCapWnd);
        }
    }

    static LRESULT CALLBACK frameCallback(HWND hWnd, LPVIDEOHDR lpVHdr) {
        WebcamTracker* self = reinterpret_cast<WebcamTracker*>(capGetUserData(hWnd));
        if (!self || !lpVHdr || !lpVHdr->lpData) return 0;
        self->processBuffer(lpVHdr->lpData, static_cast<int>(lpVHdr->dwBytesUsed));
        return 1;
    }

    void processBuffer(const unsigned char* data, int byteCount) {
        int pixels = std::min(width * height, byteCount / 3);
        if (pixels <= 0) return;

        float sumFaceX = 0.0f, sumFaceY = 0.0f, faceWeight = 0.0f;
        float motL = 0.0f, motR = 0.0f;
        int skinL = 0, skinR = 0;

        for (int i = 0; i < pixels; ++i) {
            int px = i % width;
            int py = i / width;
            // Mirrored X for natural webcam interaction
            float nx = 1.0f - (static_cast<float>(px) / static_cast<float>(width));
            float ny = static_cast<float>(py) / static_cast<float>(height);

            unsigned char b = data[i * 3 + 0];
            unsigned char g = data[i * 3 + 1];
            unsigned char r = data[i * 3 + 2];

            int diff = std::abs(int(r) - int(prevFrame[i * 3 + 2]))
                     + std::abs(int(g) - int(prevFrame[i * 3 + 1]))
                     + std::abs(int(b) - int(prevFrame[i * 3 + 0]));

            prevFrame[i * 3 + 0] = b;
            prevFrame[i * 3 + 1] = g;
            prevFrame[i * 3 + 2] = r;

            // Simple RGB skin-tone heuristic for face/eye centroid & left/right hand zones
            bool isSkin = (r > 95 && g > 40 && b > 20 && r > g && r > b && std::abs(int(r) - int(g)) > 15);

            // Upper-center region tracks head/eye gaze orientation
            if (isSkin && nx > 0.28f && nx < 0.72f && ny < 0.58f) {
                sumFaceX += nx;
                sumFaceY += ny;
                faceWeight += 1.0f;
            }

            // Left & Right hand strike zones
            if (nx < 0.36f && ny > 0.25f) {
                if (diff > 65) motL += 1.0f;
                if (isSkin) skinL++;
            } else if (nx > 0.64f && ny > 0.25f) {
                if (diff > 65) motR += 1.0f;
                if (isSkin) skinR++;
            }
        }

        if (faceWeight > 18.0f) {
            float cx = sumFaceX / faceWeight;
            float cy = sumFaceY / faceWeight;
            eyeGazeX = clampf((cx - 0.5f) * 4.2f, -1.0f, 1.0f);
            eyeGazeY = clampf((0.36f - cy) * 4.5f, -1.0f, 1.0f);
        }

        handMotionL = motL;
        handMotionR = motR;
        skinPixelsL = skinL;
        skinPixelsR = skinR;
    }
};

struct GameWorld {
    int winWidth;
    int winHeight;
    float playerHP;
    Vec3 playerAnchorPos;
    float yaw;
    float pitch;
    float targetYaw;
    float targetPitch;
    float moveX;
    float moveZ;
    bool isBlocking;
    float blockTimer;
    bool roundOver;
    bool playerWon;
    int wave;
    float screenShake;
    double lastGestureStrikeTime;
    std::string hudBannerText;

    ValveBipedRagdoll* player;
    std::vector<ValveBipedRagdoll*> enemies;
    std::vector<ShockwaveRing> shockwaves;
    std::vector<SwipeTrailPoint> swipeTrail;
    WebcamTracker webcam;

    bool keys[512];
    bool mouseDown;
    double mouseStartX, mouseStartY, mouseStartTime;
    double lastMouseX, lastMouseY;

    GameWorld()
        : winWidth(1280), winHeight(720), playerHP(100.0f),
          playerAnchorPos(0.0f, 1.85f, 8.5f),
          yaw(0.0f), pitch(0.24f), targetYaw(0.0f), targetPitch(0.24f),
          moveX(0.0f), moveZ(0.0f), isBlocking(false), blockTimer(0.0f),
          roundOver(false), playerWon(false), wave(1), screenShake(0.0f),
          lastGestureStrikeTime(0.0),
          hudBannerText("3RD-PERSON VALVEBIPED RAGDOLL ARENA // [Q] JAB [E] HOOK [F] BLAST [SPACE] GUARD [C] EYE+HAND CAM"),
          player(NULL), mouseDown(false),
          mouseStartX(0), mouseStartY(0), mouseStartTime(0), lastMouseX(0), lastMouseY(0) {
        std::memset(keys, 0, sizeof(keys));
    }
} G;

void playCombatSound(int type) {
    // Asynchronous Win32 tactical audio cues
    if (type == 0) Beep(220, 35);      // Whoosh / Light Jab
    else if (type == 1) Beep(115, 55); // Heavy Hook / Palm Blast
    else if (type == 2) Beep(520, 30); // Forearm Guard Parry
}

void spawnAllRagdolls() {
    if (G.player) {
        delete G.player;
        G.player = NULL;
    }
    for (size_t i = 0; i < G.enemies.size(); ++i) {
        delete G.enemies[i];
    }
    G.enemies.clear();
    G.shockwaves.clear();

    G.playerHP = 100.0f;
    G.playerAnchorPos = Vec3(0.0f, 1.85f, 8.5f);
    G.yaw = 0.0f;
    G.targetYaw = 0.0f;
    G.pitch = 0.24f;
    G.targetPitch = 0.24f;
    G.roundOver = false;
    G.playerWon = false;

    // 1. Third-Person Player Procedural ValveBiped Ragdoll
    FighterPalette playerPal = {
        Vec3(0.14f, 0.18f, 0.26f),
        Vec3(0.22f, 0.28f, 0.38f),
        Vec3(0.60f, 0.66f, 0.74f),
        Vec3(0.98f, 0.75f, 0.15f)
    };
    G.player = new ValveBipedRagdoll(99, "PLAYER // BIPED-00", Vec3(0.0f, 0.0f, 8.5f), playerPal, true);

    // 2. Enemy 1: Valve Biped Alpha (Amber / Crimson)
    FighterPalette enemy1Pal = {
        Vec3(0.32f, 0.11f, 0.03f),
        Vec3(0.64f, 0.21f, 0.07f),
        Vec3(0.98f, 0.72f, 0.45f),
        Vec3(0.98f, 0.45f, 0.09f)
    };
    G.enemies.push_back(new ValveBipedRagdoll(0, "BIPED-01", Vec3(-3.4f, 0.0f, -4.5f), enemy1Pal, false));

    // 3. Enemy 2: Valve Biped Beta (Cobalt / Cyan)
    FighterPalette enemy2Pal = {
        Vec3(0.04f, 0.18f, 0.30f),
        Vec3(0.05f, 0.36f, 0.54f),
        Vec3(0.49f, 0.83f, 0.98f),
        Vec3(0.13f, 0.83f, 0.93f)
    };
    G.enemies.push_back(new ValveBipedRagdoll(1, "BIPED-02", Vec3(3.4f, 0.0f, -4.5f), enemy2Pal, false));
}

void spawnShockwave(const Vec3& pos, const Vec3& dir, const Vec3& color) {
    ShockwaveRing sw;
    sw.pos = pos;
    sw.dir = dir;
    sw.color = color;
    sw.radius = 0.45f;
    sw.life = 0.45f;
    G.shockwaves.push_back(sw);
}

void executePlayerAction(char action) {
    if (G.roundOver || !G.player) return;

    Vec3 pPos = G.player->getPosition();
    Vec3 forward(-std::sin(G.yaw), 0.0f, -std::cos(G.yaw));

    if (action == 'G') {
        G.isBlocking = true;
        G.blockTimer = 0.85f;
        playCombatSound(2);
        G.hudBannerText = "VALVEBIPED DUAL-FOREARM GUARD RAISED!";
        return;
    }

    G.player->triggerPlayerStrike(action, G.yaw);

    if (action == 'L' || action == 'R') {
        bool isRight = (action == 'R');
        float reach = isRight ? 3.6f : 3.3f;
        float dmg = isRight ? 24.0f : 16.0f;
        float force = isRight ? 95.0f : 65.0f;
        bool hitAny = false;

        for (size_t i = 0; i < G.enemies.size(); ++i) {
            ValveBipedRagdoll* e = G.enemies[i];
            if (e->hp <= 0.0f) continue;
            Vec3 ePos = e->getPosition();
            Vec3 toE = ePos - pPos;
            toE.y = 0.0f;
            float dist = toE.length();
            if (dist <= reach && dist > 1e-4f) {
                float dot = forward.dot(toE / dist);
                if (dot > 0.35f) {
                    hitAny = true;
                    Vec3 imp = forward * force + Vec3(0.0f, isRight ? 38.0f : 24.0f, 0.0f);
                    e->applyRagdollImpulse(imp, ePos, dmg, isRight ? 0.95f : 0.45f);
                    spawnShockwave(ePos + Vec3(0.0f, 0.8f, 0.0f), forward,
                                   isRight ? Vec3(0.95f, 0.25f, 0.25f) : Vec3(0.98f, 0.75f, 0.15f));
                    playCombatSound(isRight ? 1 : 0);
                    G.screenShake = isRight ? 0.24f : 0.14f;
                    G.hudBannerText = std::string(isRight ? "RIGHT HOOK" : "LEFT JAB") + " STRUCK " + e->name + "!";
                }
            }
        }
        if (!hitAny) {
            playCombatSound(0);
            G.hudBannerText = std::string(isRight ? "RIGHT HOOK" : "LEFT JAB") + " — MOVE CLOSER WITH WASD / EYE GAZE!";
        }
    } else if (action == 'B') {
        Vec3 origin = pPos + Vec3(0.0f, 0.9f, 0.0f) + forward * 0.8f;
        spawnShockwave(origin, forward, Vec3(0.13f, 0.83f, 0.93f));
        playCombatSound(1);
        G.screenShake = 0.28f;
        int blasted = 0;
        for (size_t i = 0; i < G.enemies.size(); ++i) {
            ValveBipedRagdoll* e = G.enemies[i];
            if (e->hp <= 0.0f) continue;
            Vec3 ePos = e->getPosition();
            Vec3 toE = ePos - pPos;
            toE.y = 0.0f;
            float dist = toE.length();
            if (dist <= 6.8f && dist > 1e-4f && forward.dot(toE / dist) > 0.55f) {
                blasted++;
                Vec3 imp = forward * 135.0f + Vec3(0.0f, 52.0f, 0.0f);
                e->applyRagdollImpulse(imp, ePos, 22.0f, 1.35f);
            }
        }
        G.hudBannerText = blasted > 0
            ? "TELEKINETIC PALM BLAST LAUNCHED VALVEBIPED RAGDOLL(S)!"
            : "TELEKINETIC PALM BLAST SHOCKWAVE FIRED!";
    }

    // Check Victory
    int alive = 0;
    for (size_t i = 0; i < G.enemies.size(); ++i) {
        if (G.enemies[i]->hp > 0.0f) alive++;
    }
    if (alive == 0) {
        G.roundOver = true;
        G.playerWon = true;
        G.wave++;
        G.hudBannerText = "DOUBLE KNOCKOUT! PRESS [R] TO SPAWN NEXT WAVE!";
    }
}

// ============================================================================
// 5. ACTIVE RAGDOLL SIMULATION UPDATE STEP
// ============================================================================
void updateFighterPhysics(ValveBipedRagdoll* f, float dt) {
    if (f->knockdownTimer > 0.0f) f->knockdownTimer -= dt;
    if (f->attackCooldown > 0.0f) f->attackCooldown -= dt;
    if (f->hitFlash > 0.0f) f->hitFlash -= dt;

    if (f->punchProgress > 0.0f) {
        f->punchProgress -= dt;
        if (f->punchProgress <= 0.0f) {
            f->activePunchHand = 0;
            f->fingerCurlL = 0.35f;
            f->fingerCurlR = 0.35f;
        }
    }

    bool isAlive = (f->hp > 0.0f);
    bool isStanding = isAlive && (f->knockdownTimer <= 0.0f);

    if (isStanding) {
        if (f->isPlayer) {
            f->facingYaw = G.yaw + static_cast<float>(M_PI);
            Vec3 forward(-std::sin(G.yaw), 0.0f, -std::cos(G.yaw));
            Vec3 right(std::cos(G.yaw), 0.0f, -std::sin(G.yaw));

            Vec3 moveVec = forward * G.moveZ + right * G.moveX;
            float speed = moveVec.length();
            if (speed > 0.05f) {
                moveVec = moveVec / speed;
                G.playerAnchorPos += moveVec * (6.2f * dt);
                f->walkCycle += dt * 11.0f;
            } else {
                f->walkCycle += dt * 2.2f;
            }

            float rDist = std::sqrt(G.playerAnchorPos.x * G.playerAnchorPos.x +
                                    G.playerAnchorPos.z * G.playerAnchorPos.z);
            if (rDist > 14.5f) {
                float s = 14.5f / rDist;
                G.playerAnchorPos.x *= s;
                G.playerAnchorPos.z *= s;
            }

            float bob = std::fabs(std::sin(f->walkCycle)) * (speed > 0.05f ? 0.12f : 0.03f);
            Vec3 targetPelvis(G.playerAnchorPos.x, 1.92f + bob, G.playerAnchorPos.z);
            Vec3 pull = targetPelvis - f->pelvis->pos;
            f->pelvis->vel.x = pull.x * 11.0f;
            f->pelvis->vel.z = pull.z * 11.0f;
            f->pelvis->vel.y += (targetPelvis.y - f->pelvis->pos.y) * 28.0f * dt;

            f->spine2->vel.y += (2.56f + bob - f->spine2->pos.y) * 32.0f * dt;
            f->head1->vel.y  += (3.18f + bob - f->head1->pos.y) * 35.0f * dt;

            Quat desiredQuat = Quat::fromYaw(f->facingYaw);
            f->pelvis->orientation = Quat::slerp(f->pelvis->orientation, desiredQuat, 0.25f);
            f->spine2->orientation = Quat::slerp(f->spine2->orientation, desiredQuat, 0.25f);
            f->head1->orientation  = Quat::slerp(f->head1->orientation, desiredQuat, 0.25f);

            if (speed > 0.05f) {
                float stride = std::sin(f->walkCycle) * 0.35f;
                f->rFoot->applyForce(forward * (stride * 90.0f));
                f->lFoot->applyForce(forward * (-stride * 90.0f));
            }

            if (G.isBlocking) {
                f->fingerCurlL = 0.95f;
                f->fingerCurlR = 0.95f;
                Vec3 guardL = f->spine2->pos + forward * 0.55f - right * 0.24f + Vec3(0.0f, 0.35f, 0.0f);
                Vec3 guardR = f->spine2->pos + forward * 0.55f + right * 0.24f + Vec3(0.0f, 0.35f, 0.0f);
                f->lHand->vel += (guardL - f->lHand->pos) * 22.0f * dt;
                f->rHand->vel += (guardR - f->rHand->pos) * 22.0f * dt;
            }
        } else {
            // AI Enemy Procedural ValveBiped Combatant
            Vec3 pPos = G.player ? G.player->getPosition() : G.playerAnchorPos;
            Vec3 myPos = f->getPosition();
            Vec3 toPlayer(pPos.x - myPos.x, 0.0f, pPos.z - myPos.z);
            float dist = toPlayer.length();
            Vec3 dir = (dist > 1e-4f) ? (toPlayer / dist) : Vec3(0.0f, 0.0f, 1.0f);

            float flankAngle = (f->id == 0) ? 0.52f : -0.52f;
            Vec3 flankDir(
                dir.x * std::cos(flankAngle) - dir.z * std::sin(flankAngle),
                0.0f,
                dir.x * std::sin(flankAngle) + dir.z * std::cos(flankAngle)
            );

            f->facingYaw = std::atan2(dir.x, dir.z);
            f->walkCycle += dt * 8.5f;
            float bob = std::fabs(std::sin(f->walkCycle)) * 0.09f;

            f->pelvis->vel.y += (1.92f + bob - f->pelvis->pos.y) * 34.0f * dt;
            f->spine2->vel.y += (2.56f + bob - f->spine2->pos.y) * 36.0f * dt;
            f->head1->vel.y  += (3.18f + bob - f->head1->pos.y) * 38.0f * dt;

            Quat desiredQuat = Quat::fromYaw(f->facingYaw);
            f->pelvis->orientation = Quat::slerp(f->pelvis->orientation, desiredQuat, 0.22f);
            f->spine2->orientation = Quat::slerp(f->spine2->orientation, desiredQuat, 0.22f);
            f->head1->orientation  = Quat::slerp(f->head1->orientation, desiredQuat, 0.22f);

            if (dist > 2.35f) {
                float moveSpeed = 3.4f + static_cast<float>(G.wave) * 0.25f;
                f->pelvis->vel.x = flankDir.x * moveSpeed;
                f->pelvis->vel.z = flankDir.z * moveSpeed;
                float stride = std::sin(f->walkCycle) * 0.32f;
                f->rFoot->applyForce(dir * (stride * 80.0f));
                f->lFoot->applyForce(dir * (-stride * 80.0f));
            } else {
                f->pelvis->vel.x *= 0.85f;
                f->pelvis->vel.z *= 0.85f;
                if (f->attackCooldown <= 0.0f && f->windupTimer <= 0.0f && !G.roundOver) {
                    f->windupTimer = 0.42f;
                    f->activePunchHand = (std::rand() % 2 == 0) ? 'R' : 'L';
                }
            }

            if (f->windupTimer > 0.0f) {
                f->windupTimer -= dt;
                RigidBody* punchBody = (f->activePunchHand == 'R') ? f->rHand : f->lHand;
                if (f->windupTimer > 0.14f) {
                    punchBody->applyForce(dir * -65.0f + Vec3(0.0f, 35.0f, 0.0f));
                } else {
                    punchBody->applyImpulse(dir * 38.0f + Vec3(0.0f, 12.0f, 0.0f));
                }

                if (f->windupTimer <= 0.0f) {
                    f->attackCooldown = 1.45f;
                    f->activePunchHand = 0;
                    if (dist < 2.85f && G.player && G.playerHP > 0.0f) {
                        if (G.isBlocking) {
                            playCombatSound(2);
                            G.hudBannerText = "PARRIED " + f->name + "'S PUNCH WITH VALVEBIPED GUARD!";
                            f->applyRagdollImpulse(dir * -32.0f, myPos, 4.0f, 0.35f);
                        } else {
                            playCombatSound(0);
                            float dmg = 8.0f + static_cast<float>(G.wave) * 2.0f;
                            G.playerHP = std::max(0.0f, G.playerHP - dmg);
                            G.screenShake = 0.25f;
                            G.player->applyRagdollImpulse(dir * 38.0f, pPos, 0.0f, 0.0f);
                            G.hudBannerText = f->name + " LANDED A RAGDOLL HIT!";
                            if (G.playerHP <= 0.0f) {
                                G.roundOver = true;
                                G.playerWon = false;
                                G.hudBannerText = "PLAYER RAGDOLL DOWN! PRESS [R] FOR REMATCH!";
                            }
                        }
                    }
                }
            }
        }
    }

    for (size_t i = 0; i < f->bones.size(); ++i) {
        f->bones[i]->integrate(dt, -22.0f);
    }
    f->solveConstraints(6);
}

// ============================================================================
// 6. OPENGL 3D & 2D VECTOR HUD RENDERING
// ============================================================================
void drawSolidBox(float hx, float hy, float hz) {
    glBegin(GL_QUADS);
    // Front (+Z)
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(-hx, -hy,  hz); glVertex3f( hx, -hy,  hz);
    glVertex3f( hx,  hy,  hz); glVertex3f(-hx,  hy,  hz);
    // Back (-Z)
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f( hx, -hy, -hz); glVertex3f(-hx, -hy, -hz);
    glVertex3f(-hx,  hy, -hz); glVertex3f( hx,  hy, -hz);
    // Top (+Y)
    glNormal3f(0.0f, 1.0f, 0.0f);
    glVertex3f(-hx,  hy,  hz); glVertex3f( hx,  hy,  hz);
    glVertex3f( hx,  hy, -hz); glVertex3f(-hx,  hy, -hz);
    // Bottom (-Y)
    glNormal3f(0.0f, -1.0f, 0.0f);
    glVertex3f(-hx, -hy, -hz); glVertex3f( hx, -hy, -hz);
    glVertex3f( hx, -hy,  hz); glVertex3f(-hx, -hy,  hz);
    // Right (+X)
    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f( hx, -hy,  hz); glVertex3f( hx, -hy, -hz);
    glVertex3f( hx,  hy, -hz); glVertex3f( hx,  hy,  hz);
    // Left (-X)
    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(-hx, -hy, -hz); glVertex3f(-hx, -hy,  hz);
    glVertex3f(-hx,  hy,  hz); glVertex3f(-hx,  hy, -hz);
    glEnd();
}

void renderValveBipedRagdoll(const ValveBipedRagdoll* f) {
    for (size_t i = 0; i < f->bones.size(); ++i) {
        const RigidBody* b = f->bones[i];
        glPushMatrix();
        glTranslatef(b->pos.x, b->pos.y, b->pos.z);
        float mat[16];
        b->orientation.toMatrix4x4(mat);
        glMultMatrixf(mat);

        if (f->hitFlash > 0.0f) {
            glColor3f(1.0f, 1.0f, 1.0f);
        } else {
            glColor3f(b->baseColor.x, b->baseColor.y, b->baseColor.z);
        }
        drawSolidBox(b->halfExtents.x, b->halfExtents.y, b->halfExtents.z);

        // ValveBiped.forward Visor on Head1
        if (b == f->head1) {
            glPushMatrix();
            glTranslatef(0.0f, 0.03f, 0.22f);
            glColor3f(f->palette.accent.x, f->palette.accent.y, f->palette.accent.z);
            drawSolidBox(0.16f, 0.055f, 0.04f);
            glPopMatrix();
        }

        // Articulated 5-Finger Meshes (ValveBiped.Bip01_L/R_Finger0..4)
        if (b == f->lHand || b == f->rHand) {
            bool isRight = (b == f->rHand);
            float curl = isRight ? f->fingerCurlR : f->fingerCurlL;
            glColor3f(f->palette.limb.x, f->palette.limb.y, f->palette.limb.z);
            for (int finger = 0; finger < 5; ++finger) {
                bool isThumb = (finger == 0);
                float ox = isThumb ? (isRight ? -0.11f : 0.11f) : (-0.075f + (finger - 1) * 0.05f);
                float oy = isThumb ? -0.02f : -0.11f;
                float oz = isThumb ? 0.04f : 0.0f;

                glPushMatrix();
                glTranslatef(ox, oy, oz);
                if (isThumb) {
                    glRotatef((isRight ? -1.0f : 1.0f) * (12.0f + curl * 45.0f), 0.0f, 0.0f, 1.0f);
                } else {
                    glRotatef(curl * 68.0f, 1.0f, 0.0f, 0.0f);
                }
                glTranslatef(0.0f, -0.04f, 0.0f);
                drawSolidBox(0.016f, 0.042f, 0.016f);

                // Second phalanx
                glTranslatef(0.0f, -0.04f, 0.0f);
                if (!isThumb) glRotatef(curl * 62.0f, 1.0f, 0.0f, 0.0f);
                glTranslatef(0.0f, -0.035f, 0.0f);
                drawSolidBox(0.014f, 0.036f, 0.014f);
                glPopMatrix();
            }
        }
        glPopMatrix();
    }
}

void renderArenaEnvironment() {
    // Octagonal Combat Floor
    const float R = 16.0f;
    glDisable(GL_LIGHTING);
    glBegin(GL_TRIANGLE_FAN);
    glColor3f(0.09f, 0.12f, 0.18f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glColor3f(0.05f, 0.08f, 0.13f);
    for (int i = 0; i <= 8; ++i) {
        float a = (static_cast<float>(i) / 8.0f) * 2.0f * static_cast<float>(M_PI);
        glVertex3f(std::cos(a) * R, 0.0f, std::sin(a) * R);
    }
    glEnd();

    // Glowing Amber Perimeter Ring
    glLineWidth(3.0f);
    glBegin(GL_LINE_LOOP);
    glColor3f(0.96f, 0.62f, 0.04f);
    for (int i = 0; i < 8; ++i) {
        float a = (static_cast<float>(i) / 8.0f) * 2.0f * static_cast<float>(M_PI);
        glVertex3f(std::cos(a) * R, 0.02f, std::sin(a) * R);
    }
    glEnd();

    // Arena Tactical Grid Lines
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    glColor3f(0.14f, 0.19f, 0.28f);
    for (int g = -12; g <= 12; g += 2) {
        glVertex3f(static_cast<float>(g), 0.01f, -12.0f);
        glVertex3f(static_cast<float>(g), 0.01f,  12.0f);
        glVertex3f(-12.0f, 0.01f, static_cast<float>(g));
        glVertex3f( 12.0f, 0.01f, static_cast<float>(g));
    }
    glEnd();
    glEnable(GL_LIGHTING);
}

void renderShockwaves() {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (size_t i = 0; i < G.shockwaves.size(); ++i) {
        const ShockwaveRing& sw = G.shockwaves[i];
        glPushMatrix();
        glTranslatef(sw.pos.x, sw.pos.y, sw.pos.z);
        float yawDeg = std::atan2(sw.dir.x, sw.dir.z) * 180.0f / static_cast<float>(M_PI);
        glRotatef(yawDeg, 0.0f, 1.0f, 0.0f);
        glLineWidth(4.0f);
        glColor4f(sw.color.x, sw.color.y, sw.color.z, clampf(sw.life * 2.2f, 0.0f, 1.0f));
        glBegin(GL_LINE_LOOP);
        for (int s = 0; s < 24; ++s) {
            float a = (static_cast<float>(s) / 24.0f) * 2.0f * static_cast<float>(M_PI);
            glVertex3f(std::cos(a) * sw.radius, std::sin(a) * sw.radius, 0.0f);
        }
        glEnd();
        glPopMatrix();
    }
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

void draw2DBar(float x, float y, float w, float h, float pct, float r, float g, float b) {
    // Background
    glColor4f(0.08f, 0.11f, 0.17f, 0.85f);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y);
    glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();

    // Fill
    float fw = w * clampf(pct, 0.0f, 1.0f);
    glColor4f(r, g, b, 0.95f);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + fw, y);
    glVertex2f(x + fw, y + h); glVertex2f(x, y + h);
    glEnd();

    // Border
    glLineWidth(1.5f);
    glColor4f(0.45f, 0.52f, 0.65f, 0.9f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x, y); glVertex2f(x + w, y);
    glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

void render2DHUDOverlay() {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, G.winWidth, G.winHeight, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Top-Left Health Bars: Player, BIPED-01, BIPED-02
    draw2DBar(24.0f, 22.0f, 190.0f, 16.0f, G.playerHP / 100.0f, 0.98f, 0.75f, 0.15f);
    if (G.enemies.size() >= 1) {
        draw2DBar(234.0f, 22.0f, 160.0f, 16.0f, G.enemies[0]->hp / 100.0f, 0.96f, 0.35f, 0.12f);
    }
    if (G.enemies.size() >= 2) {
        draw2DBar(414.0f, 22.0f, 160.0f, 16.0f, G.enemies[1]->hp / 100.0f, 0.13f, 0.83f, 0.93f);
    }

    // Center Eye-Gaze Aim Reticle
    float cx = G.winWidth * 0.5f + G.webcam.eyeGazeX * 35.0f;
    float cy = G.winHeight * 0.5f - G.webcam.eyeGazeY * 35.0f;
    glLineWidth(2.0f);
    glColor4f(0.98f, 0.75f, 0.15f, 0.85f);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 24; ++i) {
        float a = (static_cast<float>(i) / 24.0f) * 2.0f * static_cast<float>(M_PI);
        glVertex2f(cx + std::cos(a) * 18.0f, cy + std::sin(a) * 18.0f);
    }
    glEnd();

    // Bottom-Left Eye / Move Virtual Pad Indicator
    float padX = 84.0f;
    float padY = static_cast<float>(G.winHeight) - 84.0f;
    glColor4f(0.06f, 0.09f, 0.15f, 0.78f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(padX, padY);
    for (int i = 0; i <= 28; ++i) {
        float a = (static_cast<float>(i) / 28.0f) * 2.0f * static_cast<float>(M_PI);
        glVertex2f(padX + std::cos(a) * 52.0f, padY + std::sin(a) * 52.0f);
    }
    glEnd();
    glColor4f(0.22f, 0.74f, 0.97f, 0.9f);
    glBegin(GL_TRIANGLE_FAN);
    float kx = padX + G.moveX * 34.0f;
    float ky = padY - G.moveZ * 34.0f;
    glVertex2f(kx, ky);
    for (int i = 0; i <= 20; ++i) {
        float a = (static_cast<float>(i) / 20.0f) * 2.0f * static_cast<float>(M_PI);
        glVertex2f(kx + std::cos(a) * 14.0f, ky + std::sin(a) * 14.0f);
    }
    glEnd();

    // Swipe Trail Overlay
    if (G.swipeTrail.size() >= 2) {
        glLineWidth(5.0f);
        glBegin(GL_LINE_STRIP);
        for (size_t i = 0; i < G.swipeTrail.size(); ++i) {
            glColor4f(0.98f, 0.75f, 0.15f, G.swipeTrail[i].life);
            glVertex2f(G.swipeTrail[i].x, G.swipeTrail[i].y);
        }
        glEnd();
    }

    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

// ============================================================================
// 7. GLFW INPUT & WINDOW CALLBACKS
// ============================================================================
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode; (void)mods;
    if (key >= 0 && key < 512) {
        if (action == GLFW_PRESS) G.keys[key] = true;
        else if (action == GLFW_RELEASE) G.keys[key] = false;
    }
    if (action == GLFW_PRESS) {
        if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
        else if (key == GLFW_KEY_Q) executePlayerAction('L');
        else if (key == GLFW_KEY_E) executePlayerAction('R');
        else if (key == GLFW_KEY_F) executePlayerAction('B');
        else if (key == GLFW_KEY_SPACE) executePlayerAction('G');
        else if (key == GLFW_KEY_R) {
            spawnAllRagdolls();
            G.hudBannerText = "ARENA RESET // WAVE " + std::to_string(G.wave);
        } else if (key == GLFW_KEY_C) {
            if (G.webcam.active) {
                G.webcam.stop();
                G.hudBannerText = "WEBCAM EYE+HAND TRACKING: OFF (WASD + MOUSE SWIPE ACTIVE)";
            } else if (G.webcam.start()) {
                G.hudBannerText = "WEBCAM EYE+HAND TRACKING: LIVE!";
            } else {
                G.hudBannerText = "NO WEBCAM DETECTED — USING WASD + MOUSE SWIPE CONTROLS";
            }
        }
    }
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        double mx, my;
        glfwGetCursorPos(window, &mx, &my);
        if (action == GLFW_PRESS) {
            G.mouseDown = true;
            G.mouseStartX = G.lastMouseX = mx;
            G.mouseStartY = G.lastMouseY = my;
            G.mouseStartTime = glfwGetTime();
            SwipeTrailPoint pt = { static_cast<float>(mx), static_cast<float>(my), 1.0f };
            G.swipeTrail.push_back(pt);
        } else if (action == GLFW_RELEASE && G.mouseDown) {
            G.mouseDown = false;
            double dx = mx - G.mouseStartX;
            double dy = my - G.mouseStartY;
            double dt = glfwGetTime() - G.mouseStartTime;
            double dist = std::sqrt(dx * dx + dy * dy);
            if (dt < 0.34 && dist > 55.0) {
                if (dy < -65.0 && std::fabs(dy) > std::fabs(dx)) executePlayerAction('B');
                else if (dx < 0.0) executePlayerAction('R');
                else executePlayerAction('L');
            }
        }
    }
}

void cursorPosCallback(GLFWwindow* window, double mx, double my) {
    (void)window;
    if (!G.mouseDown) return;
    double dx = mx - G.lastMouseX;
    double dy = my - G.lastMouseY;
    G.targetYaw -= static_cast<float>(dx) * 0.0055f;
    G.targetPitch = clampf(G.targetPitch + static_cast<float>(dy) * 0.004f, -0.15f, 0.75f);
    G.lastMouseX = mx;
    G.lastMouseY = my;
    SwipeTrailPoint pt = { static_cast<float>(mx), static_cast<float>(my), 1.0f };
    G.swipeTrail.push_back(pt);
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height) {
    (void)window;
    G.winWidth = std::max(1, width);
    G.winHeight = std::max(1, height);
    glViewport(0, 0, G.winWidth, G.winHeight);
}

// ============================================================================
// 8. MAIN ENTRY POINT & SIMULATION LOOP
// ============================================================================
int main() {
    std::srand(static_cast<unsigned int>(std::time(NULL)));

    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW.\n");
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(
        G.winWidth, G.winHeight,
        "VALVE BIPED // 3rd-Person Procedural Ragdoll Gesture & Eye-Control Arena",
        NULL, NULL
    );
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window.\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glfwSetKeyCallback(window, keyCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);

    // OpenGL Lighting & Depth State
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    GLfloat lightPos[] = { 12.0f, 22.0f, 14.0f, 1.0f };
    GLfloat lightAmbient[] = { 0.32f, 0.36f, 0.44f, 1.0f };
    GLfloat lightDiffuse[] = { 0.95f, 0.92f, 0.85f, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, lightAmbient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lightDiffuse);

    spawnAllRagdolls();

    double lastTime = glfwGetTime();
    double titleTimer = 0.0;

    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = static_cast<float>(std::min(now - lastTime, 0.05));
        lastTime = now;

        glfwPollEvents();

        // Poll Webcam Eye-Gaze & Hand Gesture Sensor if active
        if (G.webcam.active) {
            G.webcam.pollFrame();
            if (std::fabs(G.webcam.eyeGazeX) > 0.16f) {
                G.targetYaw -= G.webcam.eyeGazeX * 1.8f * dt;
            }
            G.moveZ = (std::fabs(G.webcam.eyeGazeY) > 0.18f) ? G.webcam.eyeGazeY : 0.0f;
            G.moveX = 0.0f;

            if (now - G.lastGestureStrikeTime > 0.55) {
                if (G.webcam.handMotionL > 110.0f && G.webcam.handMotionR > 110.0f) {
                    G.lastGestureStrikeTime = now;
                    executePlayerAction('G');
                } else if (G.webcam.handMotionL > 130.0f) {
                    G.lastGestureStrikeTime = now;
                    executePlayerAction('L');
                } else if (G.webcam.handMotionR > 130.0f) {
                    G.lastGestureStrikeTime = now;
                    executePlayerAction('R');
                } else if (G.webcam.skinPixelsL + G.webcam.skinPixelsR > 1600) {
                    G.lastGestureStrikeTime = now;
                    executePlayerAction('B');
                }
            }
        } else {
            // Keyboard WASD / Arrow FPS Movement
            float kx = 0.0f, kz = 0.0f;
            if (G.keys[GLFW_KEY_W] || G.keys[GLFW_KEY_UP])    kz += 1.0f;
            if (G.keys[GLFW_KEY_S] || G.keys[GLFW_KEY_DOWN])  kz -= 1.0f;
            if (G.keys[GLFW_KEY_A] || G.keys[GLFW_KEY_LEFT])  kx -= 1.0f;
            if (G.keys[GLFW_KEY_D] || G.keys[GLFW_KEY_RIGHT]) kx += 1.0f;
            G.moveX = kx;
            G.moveZ = kz;
        }

        if (G.blockTimer > 0.0f) {
            G.blockTimer -= dt;
            if (G.blockTimer <= 0.0f) G.isBlocking = false;
        }

        // Step Procedural ValveBiped Ragdoll Physics
        if (G.player) updateFighterPhysics(G.player, dt);
        for (size_t i = 0; i < G.enemies.size(); ++i) {
            updateFighterPhysics(G.enemies[i], dt);
        }

        // Update Shockwaves & Swipe Trails
        for (size_t i = 0; i < G.shockwaves.size();) {
            G.shockwaves[i].life -= dt;
            G.shockwaves[i].pos += G.shockwaves[i].dir * (14.0f * dt);
            G.shockwaves[i].radius += 6.5f * dt;
            if (G.shockwaves[i].life <= 0.0f) G.shockwaves.erase(G.shockwaves.begin() + i);
            else ++i;
        }
        for (size_t i = 0; i < G.swipeTrail.size();) {
            G.swipeTrail[i].life -= 2.8f * dt;
            if (G.swipeTrail[i].life <= 0.0f) G.swipeTrail.erase(G.swipeTrail.begin() + i);
            else ++i;
        }

        // Update Window Title Telemetry
        titleTimer += dt;
        if (titleTimer >= 0.25) {
            titleTimer = 0.0;
            char titleBuf[256];
            float e0 = G.enemies.size() > 0 ? G.enemies[0]->hp : 0.0f;
            float e1 = G.enemies.size() > 1 ? G.enemies[1]->hp : 0.0f;
            std::snprintf(
                titleBuf, sizeof(titleBuf),
                "VALVE BIPED // HP: %.0f | BIPED-01: %.0f | BIPED-02: %.0f | Wave %d | Cam[C]: %s | %s",
                G.playerHP, e0, e1, G.wave, G.webcam.statusLabel.c_str(), G.hudBannerText.c_str()
            );
            glfwSetWindowTitle(window, titleBuf);
        }

        // Render Frame
        glClearColor(0.035f, 0.05f, 0.085f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float aspect = static_cast<float>(G.winWidth) / static_cast<float>(G.winHeight);
        gluPerspective(65.0, aspect, 0.1, 150.0);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        // Smooth Third-Person Over-Shoulder Camera
        G.yaw = lerpf(G.yaw, G.targetYaw, 0.16f);
        G.pitch = lerpf(G.pitch, G.targetPitch, 0.16f);

        Vec3 targetPos = G.player ? G.player->getPosition() : G.playerAnchorPos;
        Vec3 forward(-std::sin(G.yaw), 0.0f, -std::cos(G.yaw));
        Vec3 right(std::cos(G.yaw), 0.0f, -std::sin(G.yaw));

        Vec3 camPos = targetPos
                    - forward * 4.4f
                    + right * 0.85f
                    + Vec3(0.0f, 1.55f + std::sin(G.pitch) * 1.4f, 0.0f);

        if (G.screenShake > 0.0f) {
            camPos.x += ((std::rand() % 100) / 50.0f - 1.0f) * G.screenShake;
            camPos.y += ((std::rand() % 100) / 50.0f - 1.0f) * G.screenShake;
            G.screenShake = std::max(0.0f, G.screenShake - 0.9f * dt);
        }

        Vec3 lookAtPt = targetPos + Vec3(0.0f, 0.85f, 0.0f) + forward * 3.2f;
        gluLookAt(camPos.x, camPos.y, camPos.z, lookAtPt.x, lookAtPt.y, lookAtPt.z, 0.0f, 1.0f, 0.0f);

        renderArenaEnvironment();
        if (G.player) renderValveBipedRagdoll(G.player);
        for (size_t i = 0; i < G.enemies.size(); ++i) {
            renderValveBipedRagdoll(G.enemies[i]);
        }
        renderShockwaves();
        render2DHUDOverlay();

        glfwSwapBuffers(window);
    }

    G.webcam.stop();
    if (G.player) delete G.player;
    for (size_t i = 0; i < G.enemies.size(); ++i) delete G.enemies[i];
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}