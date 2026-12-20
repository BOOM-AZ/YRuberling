#include <iostream>
#include <vector>
#include <cmath>
#include <string>
#include <algorithm>
#include <deque>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_glfw.h"
#include "imgui/backends/imgui_impl_opengl3.h"
#include "imgui/misc/cpp/imgui_stdlib.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "camera.hpp"
#include "marching.h"

struct TrailPoint {
    glm::vec3 pos;
    double timestamp;
};

struct Planet {
    glm::vec3 position;
    glm::vec3 velocity;
    float mass;
    float scale;
    float rotationSpeed;
    bool hasAtmosphere;
    float planetRadius;
    float atmoRadius;
    glm::vec3 rayleighBeta;

    float cloudCoverage;
    float cloudHeight;
    float cloudThickness;
    float cloudSwirl;
    glm::vec3 cloudColor;

    int orbitParentIdx = -1;
    glm::vec3 trailColor = glm::vec3(0.4f, 0.75f, 1.0f);
    std::deque<TrailPoint> trail;
};

struct TransformNode {
    std::string name;
    glm::vec3 position;
    glm::vec3 scale;
};

class app
{
private:
    unsigned int start_w = 800;
    unsigned int start_h = 600;


    std::vector<float> vertices;
    std::vector<unsigned int> indices;

    // post-process
    unsigned int emptyVAO;
    unsigned int depthTex;

    unsigned int atmoShaderProgram;

    #include "shaders.h"

    std::vector<TransformNode> nodes = {
        { "Player", { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
        { "Enemy",  { 5.0f, 0.0f, -3.0f }, { 1.5f, 1.5f, 1.5f } }
    };

public:
    GLFWwindow *window;

    const float G = 6.67e-11;
    const float sunMass = 3e22;
    glm::vec3 sunPos = glm::vec3(0.0f, 0.0f, 0.0f);

    // test
    unsigned int VBO; 
    unsigned int VAO;
    unsigned int EBO;

    unsigned int vertexShader;
    unsigned int fragmentShader;
    unsigned int shaderProgram;

    // trait
    unsigned int trailVAO, trailVBO, trailShaderProgram;
    unsigned int sunShaderProgram;

    // texture
    unsigned int terrainTex;

    // camera
    Camera camera;

    std::vector<Planet> planets = {
        // ear
        
        { glm::vec3(50000.0f, 0.0f, 0.0f), glm::vec3(0.0f), 4e20, 1.0f, 0.0f, true, 1000.0f, 1700.0f, glm::vec3(5.8f, 13.5f, 33.1f),
            0.24f, 0.45f, 0.12f, 0.0f, glm::vec3(1.0f, 0.98f, 0.95f) },
        /*
        // martin
        { glm::vec3(75000.0f, 670.0f, 9000.0f), glm::vec3(0.0f), 7e18, 0.7f, 0.0f, true, 1000.0f, 1700.0f, glm::vec3(19.9f, 12.0f, 5.8f),
            0.18f, 0.45f, 0.12f, 0.1f, glm::vec3(1.0f, 0.85f, 0.72f) },

        // moon
        { glm::vec3(53000.0f, -330.0f, 0.0f), glm::vec3(0.0f), 1e18, 0.25f, 0.0f, true, 1000.0f, 1600.0f, glm::vec3(7.8f, 14.5f, 13.1f),
            0.85f, 0.65f, 0.45f, 1.0f, glm::vec3(0.95f, 0.78f, 0.55f), 0 }
        //*/
            
    };
    
    // model
    glm::mat4 model = glm::mat4(1.0f);

    void run() 
    {
        init();
        loop();
        destruct();
    }

    void loop() 
    {
        glm::dvec2 last_mouse = glm::dvec2(0.0);
        glm::dvec2 delta_mouse = glm::dvec2(0.0);

        double last_time = glfwGetTime();
        double dt = 1.0 / 60.0;

        glm::vec3 gravity_center = planets.empty() ? glm::vec3(0.0f) : planets[0].position;

        // depth
        glEnable(GL_DEPTH_TEST);

        // init velocities
        for (auto& p : planets) {
            p.velocity = circularOrbitVel(p.position);
        }

        // edit moon
        //planets[2].velocity += glm::vec3(0.0f, 0.0f, 2900.0f);

        double not_spawning = glfwGetTime();

        bool isPaused = false;
        bool pauseKeyWasPressed = false;
        double simTime = 0.0;

        float sim_speed = 1.0;

        float historyLifetime = 60.0f;

        // io
        ImGuiIO& io = ImGui::GetIO();
        
        while (!glfwWindowShouldClose(window)) 
        {
            // clear screen
            glClearColor(0.01, 0.02, 0.03, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            // viewport
            int width, height;
            glfwGetFramebufferSize(window, &width, &height);
            glViewport(0, 0, width, height);

            // update delta mouse
            glm::dvec2 this_mouse = glm::dvec2(0.0);
            glfwGetCursorPos(window, &this_mouse.x, &this_mouse.y);
            delta_mouse = this_mouse - last_mouse;
            last_mouse = this_mouse;

            // dt
            double this_time = glfwGetTime();
            dt = this_time - last_time;
            last_time = this_time;

            bool pauseKeyPressed = (glfwGetKey(window, GLFW_KEY_P) == GLFW_PRESS);
            if (pauseKeyPressed && !pauseKeyWasPressed) {
                isPaused = !isPaused;
                std::cout << (isPaused ? "SIMULATION PAUSED" : "SIMULATION RESUMED") << std::endl;
            }
            pauseKeyWasPressed = pauseKeyPressed;

            // 2. Save positions before physics step
            std::vector<glm::vec3> prevPositions(planets.size());
            for (size_t i = 0; i < planets.size(); ++i) {
                prevPositions[i] = planets[i].position;
            }

            float clampedDt = std::min(static_cast<float>(dt), 0.05f);

            // only step if not paused
            if (!isPaused) {
                simTime += dt;
                stepNBody(clampedDt * sim_speed, G, sunPos, sunMass);
                updateDominantAttractors();

                const double historyLifetime = 20.0;
                const size_t maxTrailPoints  = 400;
                const float minRecordDist    = 15.0f;

                for (size_t idx = 0; idx < planets.size(); ++idx) {
                    auto& p = planets[idx];
                    glm::vec3 refPos = (p.orbitParentIdx >= 0) ? planets[p.orbitParentIdx].position : sunPos;
                    glm::vec3 relPos = p.position - refPos;

                    while (!p.trail.empty() && (simTime - p.trail.front().timestamp) > historyLifetime) {
                        p.trail.pop_front();
                    }

                    if (p.trail.empty() || glm::length(relPos - p.trail.back().pos) >= minRecordDist) {
                        p.trail.push_back({ relPos, simTime });
                        if (p.trail.size() > maxTrailPoints) {
                            p.trail.pop_front();
                        }
                    }
                }
            }

            // find near
            int nearestIdx = -1;
            float minSurfaceDist = std::numeric_limits<float>::max();

            for (size_t i = 0; i < planets.size(); ++i) {
                float surfaceDist = glm::length((glm::vec3)camera.position - planets[i].position) - (planets[i].planetRadius * planets[i].scale);
                if (surfaceDist < minSurfaceDist) {
                    minSurfaceDist = surfaceDist;
                    nearestIdx = static_cast<int>(i);
                }
            }

            // carry camera
            if (nearestIdx != -1) {
                glm::vec3 camPos = glm::vec3(camera.position);
                glm::vec3 planetDelta = planets[nearestIdx].position - prevPositions[nearestIdx];

                // move infl
                float carryInfluence = 1.0f - glm::smoothstep(250.0f, 900.0f, minSurfaceDist);
                camera.position += glm::dvec3(planetDelta * carryInfluence);
                camPos = glm::vec3(camera.position);

                float surfaceInfluence = 1.0f - glm::smoothstep(300.0f, 800.0f, minSurfaceDist);
                
                glm::vec3 toCam = camPos - planets[nearestIdx].position;
                glm::vec3 planetUp = (glm::length(toCam) > 0.001f) ? glm::normalize(toCam) : glm::vec3(0.0f, 1.0f, 0.0f);
                glm::vec3 worldUp  = glm::vec3(0.0f, 1.0f, 0.0f);

                glm::vec3 targetUp = glm::mix(worldUp, planetUp, surfaceInfluence);
                if (glm::length(targetUp) < 0.001f) {
                    targetUp = glm::vec3(0.0f, 0.0f, 1.0f);
                } else {
                    targetUp = glm::normalize(targetUp);
                }

                static glm::vec3 currentUp = glm::vec3(0.0f, 1.0f, 0.0f);
                float alignSpeed = 3.0f;
                float t = 1.0f - std::exp(-alignSpeed * clampedDt);
                currentUp = glm::normalize(glm::mix(currentUp, targetUp, t));

                glm::vec3 virtualGravityCenter = camPos - currentUp * 100.0f;
                camera.updateSurfaceAlignment(camera.position, virtualGravityCenter);
            }


            // update camera
            camera.updateCamera(window, delta_mouse, dt, io);

            // draw
            updateMatrix((float)glfwGetTime());

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, terrainTex);
            glBindVertexArray(VAO);

            // enable culling
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);

            for (const auto& p : planets) {
                glm::mat4 m = glm::translate(glm::mat4(1.0f), p.position);
                m = glm::rotate(m, (float)this_time * p.rotationSpeed, glm::vec3(0.0f, 1.0f, 0.0f));
                m = glm::scale(m, glm::vec3(p.scale));

                glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "uTransform"), 1, GL_FALSE, glm::value_ptr(m));
                glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 6));
            }
            glBindVertexArray(0);

            // disable culling
            glDisable(GL_CULL_FACE);

            // proj
            float fov = glm::radians(camera.fov);
            float aspectRatio = (width > 0 && height > 0) ? static_cast<float>(width) / height : 1.0f;
            glm::mat4 projection = glm::perspective(fov, aspectRatio, camera.near, camera.far);

            // traits
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);

            glUseProgram(trailShaderProgram);
            glUniformMatrix4fv(glGetUniformLocation(trailShaderProgram, "uView"), 1, GL_FALSE, glm::value_ptr(camera.view));
            glUniformMatrix4fv(glGetUniformLocation(trailShaderProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(projection));
            glUniform1f(glGetUniformLocation(trailShaderProgram, "uFarPlane"), camera.far);

            glBindVertexArray(trailVAO);
            glBindBuffer(GL_ARRAY_BUFFER, trailVBO);

            auto futureTrails = predictFutureTrails(300, dt * 10.0f);
            std::vector<float> lineData;

            for (size_t idx = 0; idx < planets.size(); ++idx) {
                const auto& p = planets[idx];
                glm::vec3 liveRefPos = (p.orbitParentIdx >= 0) ? planets[p.orbitParentIdx].position : sunPos;

                // the history
                if (!p.trail.empty()) {
                    lineData.clear();
                    lineData.reserve((p.trail.size() + 1) * 4);

                    for (size_t i = 0; i < p.trail.size(); ++i) {
                        float ageRatio = static_cast<float>((this_time - p.trail[i].timestamp) / historyLifetime);
                        float alpha = glm::clamp(1.0f - ageRatio, 0.0f, 1.0f) * 0.85f;

                        glm::vec3 worldPt = liveRefPos + p.trail[i].pos;
                        lineData.insert(lineData.end(), { worldPt.x, worldPt.y, worldPt.z, alpha });
                    }

                    lineData.insert(lineData.end(), { p.position.x, p.position.y, p.position.z, 0.85f });

                    glUniform3fv(glGetUniformLocation(trailShaderProgram, "uTrailColor"), 1, glm::value_ptr(p.trailColor));
                    glBufferData(GL_ARRAY_BUFFER, lineData.size() * sizeof(float), lineData.data(), GL_DYNAMIC_DRAW);
                    glDrawArrays(GL_LINE_STRIP, 0, static_cast<GLsizei>(lineData.size() / 4));
                }

                // the future
                const auto& future = futureTrails[idx];
                if (future.size() >= 2) {
                    lineData.clear();
                    lineData.reserve(future.size() * 4);

                    for (size_t i = 0; i < future.size(); ++i) {
                        float progress = static_cast<float>(i) / static_cast<float>(future.size() - 1);
                        float alpha = (1.0f - progress) * 0.65f;

                        glm::vec3 worldPt = liveRefPos + future[i];
                        lineData.insert(lineData.end(), { worldPt.x, worldPt.y, worldPt.z, alpha });
                    }

                    glm::vec3 futureColor = glm::mix(p.trailColor, glm::vec3(1.0f), 0.35f);
                    glUniform3fv(glGetUniformLocation(trailShaderProgram, "uTrailColor"), 1, glm::value_ptr(futureColor));
                    glBufferData(GL_ARRAY_BUFFER, lineData.size() * sizeof(float), lineData.data(), GL_DYNAMIC_DRAW);
                    glDrawArrays(GL_LINE_STRIP, 0, static_cast<GLsizei>(lineData.size() / 4));
                }
            }

            glBindVertexArray(0);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);


            //
            //
            // POST.

            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, depthTex);

            // not performant to run every frame but im too lazy
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);

            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            glDisable(GL_DEPTH_TEST);

            glm::mat4 invView = glm::inverse(camera.view);
            glm::vec3 exactCamPos = glm::vec3(invView[3]);

            glUseProgram(atmoShaderProgram);
            glUniform1i(glGetUniformLocation(atmoShaderProgram, "uDepthTex"), 1);
            glUniformMatrix4fv(glGetUniformLocation(atmoShaderProgram, "uInvProjection"), 1, GL_FALSE, glm::value_ptr(glm::inverse(projection)));
            glUniformMatrix4fv(glGetUniformLocation(atmoShaderProgram, "uInvView"), 1, GL_FALSE, glm::value_ptr(invView));
            glUniform3fv(glGetUniformLocation(atmoShaderProgram, "uCameraPos"), 1, glm::value_ptr(exactCamPos));
            glUniform3fv(glGetUniformLocation(atmoShaderProgram, "uSunPos"), 1, glm::value_ptr(sunPos));
            glUniform1f(glGetUniformLocation(atmoShaderProgram, "uTime"), static_cast<float>(this_time));
            glUniform1f(glGetUniformLocation(atmoShaderProgram, "uFarPlane"), camera.far);

            glBindVertexArray(emptyVAO);

            for (const auto& p : planets) {
                if (!p.hasAtmosphere) continue;

                glUniform3fv(glGetUniformLocation(atmoShaderProgram, "uPlanetCenter"), 1, glm::value_ptr(p.position));
                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uPlanetRadius"), p.planetRadius * p.scale);
                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uAtmoRadius"), p.atmoRadius * p.scale);
                glUniform3fv(glGetUniformLocation(atmoShaderProgram, "uBetaRayleigh"), 1, glm::value_ptr(p.rayleighBeta));

                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uCloudCoverage"), p.cloudCoverage);
                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uCloudHeight"), p.cloudHeight);
                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uCloudThickness"), p.cloudThickness);
                glUniform1f(glGetUniformLocation(atmoShaderProgram, "uCloudSwirl"), p.cloudSwirl);
                glUniform3fv(glGetUniformLocation(atmoShaderProgram, "uCloudColor"), 1, glm::value_ptr(p.cloudColor));

                glDrawArrays(GL_TRIANGLES, 0, 3);
            }

            glBlendFunc(GL_ONE, GL_ONE);

            glUseProgram(sunShaderProgram);
            glUniform1i(glGetUniformLocation(sunShaderProgram, "uDepthTex"), 1);
            glUniformMatrix4fv(glGetUniformLocation(sunShaderProgram, "uInvProjection"), 1, GL_FALSE, glm::value_ptr(glm::inverse(projection)));
            glUniformMatrix4fv(glGetUniformLocation(sunShaderProgram, "uInvView"), 1, GL_FALSE, glm::value_ptr(invView));
            glUniformMatrix4fv(glGetUniformLocation(sunShaderProgram, "uViewProjection"), 1, GL_FALSE, glm::value_ptr(projection * camera.view));

            glUniform3fv(glGetUniformLocation(sunShaderProgram, "uCameraPos"), 1, glm::value_ptr(exactCamPos));
            glUniform3fv(glGetUniformLocation(sunShaderProgram, "uSunPos"), 1, glm::value_ptr(sunPos));
            glUniform1f(glGetUniformLocation(sunShaderProgram, "uSunRadius"), 260.0f);
            glUniform1f(glGetUniformLocation(sunShaderProgram, "uAspectRatio"), aspectRatio);
            glUniform1f(glGetUniformLocation(sunShaderProgram, "uTime"), static_cast<float>(this_time));
            glUniform1f(glGetUniformLocation(sunShaderProgram, "uFarPlane"), camera.far);

            glDrawArrays(GL_TRIANGLES, 0, 3);

            glBindVertexArray(0);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glActiveTexture(GL_TEXTURE0);

            // imgui render over all
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();

            ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);

            ImGui::Begin("Planet Editor");
                ImGui::SliderFloat("Sim Speed", &sim_speed, 0.01f, 50.0f, "%.1f");
                RenderPlanetEditor(planets);
            ImGui::End();

            // render imgui
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            

            // swap
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
    }

    void init()
    {
        glfwInit();

        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);

        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

        #ifdef __APPLE__
            glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
        #endif

        glfwWindowHint(GLFW_DEPTH_BITS, 24);

        window = glfwCreateWindow(start_w, start_h, "Hello!", nullptr, nullptr);
        glfwMakeContextCurrent(window);

        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
            std::cout << "Glad to not be" << std::endl;
        }

        // swap
        glfwSwapInterval(1);

        // edit
        glClearDepth(1.0);
        glDepthFunc(GL_LESS);

        //
        // 
        //

        // compile vert and frag
        vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
        glCompileShader(vertexShader);

        fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragmentShader, 1, &fragmentShaderSource, NULL);
        glCompileShader(fragmentShader);

        // compile shader main
        shaderProgram = glCreateProgram();
        glAttachShader(shaderProgram, vertexShader);
        glAttachShader(shaderProgram, fragmentShader);
        glLinkProgram(shaderProgram);

        glUseProgram(shaderProgram);
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        //

        // compile vert and frag POST
        unsigned int post_vertexShader;
        post_vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(post_vertexShader, 1, &atmoVertexShaderSource, NULL);
        glCompileShader(post_vertexShader);


        unsigned int post_fragmentShader;
        post_fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(post_fragmentShader, 1, &atmoFragmentShaderSource, NULL);
        glCompileShader(post_fragmentShader);

        // compile shader POST
        atmoShaderProgram = glCreateProgram();
        glAttachShader(atmoShaderProgram, post_vertexShader);
        glAttachShader(atmoShaderProgram, post_fragmentShader);
        glLinkProgram(atmoShaderProgram);

        //glUseProgram(atmoShaderProgram);
        glDeleteShader(post_vertexShader);
        glDeleteShader(post_fragmentShader);

        //

        // generate
        glGenBuffers(1, &VBO);
        glGenVertexArrays(1, &VAO);

        // build
        buildPlanetTerrain(vertices, 1000.0f, 20);

        // bind upload
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);

        // vert attrib
        GLsizei stride = 6 * sizeof(float);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(0);

        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);

        // gen bind terrain texture
        glGenTextures(1, &terrainTex);
        glBindTexture(GL_TEXTURE_2D, terrainTex);

        // tex params
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // load tex
        int texWidth, texHeight, nrChannels;
        stbi_set_flip_vertically_on_load(true);
        unsigned char* data = stbi_load("src/texture.png", &texWidth, &texHeight, &nrChannels, 4);
        if (data) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texWidth, texHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            glGenerateMipmap(GL_TEXTURE_2D);
        } else {
            std::cout << "Texture failed: " << stbi_failure_reason() << std::endl;
        }
        stbi_image_free(data);

        // update uniforms
        glUseProgram(shaderProgram);
        glUniform1i(glGetUniformLocation(shaderProgram, "uTerrainTex"), 0);
        glUniform1f(glGetUniformLocation(shaderProgram, "uTexScale"), 0.25f);


        // load post-process
        glGenVertexArrays(1, &emptyVAO);

        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glGenTextures(1, &depthTex);
        glBindTexture(GL_TEXTURE_2D, depthTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, fbW, fbH, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // trait init
        unsigned int tVert = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(tVert, 1, &trailVertexShaderSource, NULL);
        glCompileShader(tVert);

        unsigned int tFrag = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(tFrag, 1, &trailFragmentShaderSource, NULL);
        glCompileShader(tFrag);

        trailShaderProgram = glCreateProgram();
        glAttachShader(trailShaderProgram, tVert);
        glAttachShader(trailShaderProgram, tFrag);
        glLinkProgram(trailShaderProgram);
        glDeleteShader(tVert);
        glDeleteShader(tFrag);

        glGenVertexArrays(1, &trailVAO);
        glGenBuffers(1, &trailVBO);

        glBindVertexArray(trailVAO);
        glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
        glBufferData(GL_ARRAY_BUFFER, 1024 * 4 * sizeof(float), NULL, GL_DYNAMIC_DRAW);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glBindVertexArray(0);


        unsigned int sVert = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(sVert, 1, &sunVertexShaderSource, NULL);
        glCompileShader(sVert);

        unsigned int sFrag = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(sFrag, 1, &sunFragmentShaderSource, NULL);
        glCompileShader(sFrag);

        sunShaderProgram = glCreateProgram();
        glAttachShader(sunShaderProgram, sVert);
        glAttachShader(sunShaderProgram, sFrag);
        glLinkProgram(sunShaderProgram);
        glDeleteShader(sVert);
        glDeleteShader(sFrag);

        // imgui init
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        ImGui::StyleColorsDark();

        ImGui_ImplGlfw_InitForOpenGL(window, true);
        ImGui_ImplOpenGL3_Init("#version 330");
    }

    void destruct() 
    {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

        glfwDestroyWindow(window);
        glfwTerminate();
    }

    //          //
    //          //
    //  helper  //
    //          //
    //          //

    void updateMatrix(float time) 
    {
        glUseProgram(shaderProgram);

        unsigned int uTransformLoc = glGetUniformLocation(shaderProgram, "uTransform");
        unsigned int uProjectionLoc = glGetUniformLocation(shaderProgram, "uProjection");
        unsigned int uViewLoc = glGetUniformLocation(shaderProgram, "uView");
        unsigned int uSunLoc = glGetUniformLocation(shaderProgram, "uSunPos");

        glm::mat4 transform = model;
        glm::mat4 projection;
        glm::mat4 view = camera.view;

        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);

        float fov = glm::radians(camera.fov);
        float aspectRatio = (width > 0 && height > 0) ? static_cast<float>(width) / height : 1.0f;
        projection = glm::perspective(fov, aspectRatio, camera.near, camera.far);

        glUniformMatrix4fv(uTransformLoc, 1, GL_FALSE, glm::value_ptr(transform));
        glUniformMatrix4fv(uProjectionLoc, 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(uViewLoc, 1, GL_FALSE, glm::value_ptr(view));
        glUniform3fv(uSunLoc, 1, glm::value_ptr(sunPos));
        glUniform1f(glGetUniformLocation(shaderProgram, "uFarPlane"), camera.far);
    }

    // n body
    glm::vec3 circularOrbitVel(glm::vec3 pos) {
        glm::vec3 offset = pos - sunPos;
        float dist = glm::length(offset);
        if (dist < 0.001f) return glm::vec3(0.0f);
        float speed = std::sqrt((G * sunMass) / dist);
        
        glm::vec3 tangent = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), offset));
        return tangent * speed;
    };

    void stepNBody(float dt, float G, const glm::vec3& sunPos, float sunMass) {
        dt = std::min(dt, 0.05f);

        const float softening = 25.0f;
        size_t count = planets.size();
        std::vector<glm::vec3> accel(count, glm::vec3(0.0f));

        auto computeAccelerations = [&](std::vector<glm::vec3>& outAccel) {
            for (size_t i = 0; i < count; ++i) {

                glm::vec3 toSun = sunPos - planets[i].position;
                float distSqSun = glm::dot(toSun, toSun) + softening * softening;
                outAccel[i] = toSun * (G * sunMass / (distSqSun * std::sqrt(distSqSun)));


                for (size_t j = 0; j < count; ++j) {
                    if (i == j) continue;
                    glm::vec3 diff = planets[j].position - planets[i].position;
                    float distSq = glm::dot(diff, diff) + softening * softening;
                    outAccel[i] += diff * (G * planets[j].mass / (distSq * std::sqrt(distSq)));
                }
            }
        };


        computeAccelerations(accel);
        for (size_t i = 0; i < count; ++i) {
            planets[i].velocity += accel[i] * (0.5f * dt);
            planets[i].position += planets[i].velocity * dt;
        }

        std::vector<glm::vec3> newAccel(count, glm::vec3(0.0f));
        computeAccelerations(newAccel);
        for (size_t i = 0; i < count; ++i) {
            planets[i].velocity += newAccel[i] * (0.5f * dt);
        }
    }

    std::vector<std::vector<glm::vec3>> predictFutureTrails(int steps = 180, float simDt = 0.08f) {
        struct GhostBody {
            glm::vec3 pos;
            glm::vec3 vel;
            float mass;
        };

        size_t count = planets.size();
        std::vector<GhostBody> ghosts(count);
        for (size_t i = 0; i < count; ++i) {
            ghosts[i] = { planets[i].position, planets[i].velocity, planets[i].mass };
        }

        std::vector<std::vector<glm::vec3>> predictions(count);
        for (auto& pred : predictions) {
            pred.reserve(steps + 1);
        }

        const float softening = 25.0f;
        std::vector<glm::vec3> accel(count);
        std::vector<glm::vec3> newAccel(count);

        auto computeGhostAccel = [&](const std::vector<GhostBody>& bodies, std::vector<glm::vec3>& outA) {
            for (size_t i = 0; i < count; ++i) {
                glm::vec3 toSun = sunPos - bodies[i].pos;
                float distSqSun = glm::dot(toSun, toSun) + softening * softening;
                outA[i] = toSun * (G * sunMass / (distSqSun * std::sqrt(distSqSun)));

                for (size_t j = 0; j < count; ++j) {
                    if (i == j) continue;
                    glm::vec3 diff = bodies[j].pos - bodies[i].pos;
                    float distSq = glm::dot(diff, diff) + softening * softening;
                    outA[i] += diff * (G * bodies[j].mass / (distSq * std::sqrt(distSq)));
                }
            }
        };

        for (int s = 0; s < steps; ++s) {
            for (size_t i = 0; i < count; ++i) {
                int parent = planets[i].orbitParentIdx;
                glm::vec3 refPos = (parent >= 0) ? ghosts[parent].pos : sunPos;
                predictions[i].push_back(ghosts[i].pos - refPos);
            }

            computeGhostAccel(ghosts, accel);
            for (size_t i = 0; i < count; ++i) {
                ghosts[i].vel += accel[i] * (0.5f * simDt);
                ghosts[i].pos += ghosts[i].vel * simDt;
            }

            computeGhostAccel(ghosts, newAccel);
            for (size_t i = 0; i < count; ++i) {
                ghosts[i].vel += newAccel[i] * (0.5f * simDt);
            }
        }

        return predictions;
    }
    void updateDominantAttractors() {
        const float softening = 25.0f;

        for (size_t i = 0; i < planets.size(); ++i) {
            int bestParent = -1;

            // Sun Gravity 
            glm::vec3 toSun = sunPos - planets[i].position;
            float distSqSun = glm::dot(toSun, toSun) + softening * softening;
            float maxPull = sunMass / distSqSun;

            // compare to SUSSIER body
            for (size_t j = 0; j < planets.size(); ++j) {
                if (i == j) continue;

                // Large loops
                if (planets[j].mass <= planets[i].mass) continue;

                glm::vec3 diff = planets[j].position - planets[i].position;
                float distSq = glm::dot(diff, diff) + softening * softening;
                float pull = planets[j].mass / distSq;

                if (pull > maxPull) {
                    maxPull = pull;
                    bestParent = static_cast<int>(j);
                }
            }


            if (planets[i].orbitParentIdx != bestParent) {
                planets[i].orbitParentIdx = bestParent;
                planets[i].trail.clear();
            }
        }
    }

    void RenderPlanetEditor(std::vector<Planet>& planets) {
        ImGui::Begin("Planet Editor");

        if (ImGui::Button("+ Add Planet")) {
            Planet p{};
            p.position = glm::vec3(0.0f);
            p.velocity = glm::vec3(0.0f);
            p.mass = 1e18f;
            p.scale = 1.0f;
            p.rotationSpeed = 0.0f;
            p.hasAtmosphere = true;
            p.planetRadius = 1000.0f;
            p.atmoRadius = 1700.0f;
            p.rayleighBeta = glm::vec3(5.8f, 13.5f, 33.1f);
            p.cloudCoverage = 0.25f;
            p.cloudHeight = 0.45f;
            p.cloudThickness = 0.12f;
            p.cloudSwirl = 0.0f;
            p.cloudColor = glm::vec3(1.0f);
            planets.push_back(p);
        }

        ImGui::SameLine();
        ImGui::Text("Total: %zu", planets.size());
        ImGui::Separator();

        for (int i = 0; i < static_cast<int>(planets.size()); ++i) {
            Planet& p = planets[i];
            ImGui::PushID(i);

            std::string header = "Planet " + std::to_string(i) + "###planet_header";
            if (ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::Indent();

                // Physics
                if (ImGui::TreeNodeEx("Physics and Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                    ImGui::DragFloat3("Position", glm::value_ptr(p.position), 100.0f, 0.0f, 0.0f, "%.1f");
                    ImGui::DragFloat3("Velocity", glm::value_ptr(p.velocity), 1.0f, 0.0f, 0.0f, "%.2f");
                    

                    ImGui::InputFloat("Mass (kg)", &p.mass, 0.0f, 0.0f, "%.3e");
                    
                    ImGui::DragFloat("Scale", &p.scale, 0.01f, 0.001f, 100.0f);
                    ImGui::DragFloat("Rotation Speed", &p.rotationSpeed, 0.01f);
                    ImGui::DragFloat("Planet Radius", &p.planetRadius, 10.0f, 1.0f, 100000.0f);
                    ImGui::TreePop();
                }

                // Atmosphere
                if (ImGui::TreeNode("Atmosphere")) {
                    ImGui::Checkbox("Has Atmosphere", &p.hasAtmosphere);
                    ImGui::BeginDisabled(!p.hasAtmosphere);
                    ImGui::DragFloat("Atmo Radius", &p.atmoRadius, 10.0f, p.planetRadius, 200000.0f);
                    ImGui::DragFloat3("Rayleigh Beta", glm::value_ptr(p.rayleighBeta), 0.1f, 0.0f, 100.0f);
                    ImGui::EndDisabled();
                    ImGui::TreePop();
                }

                // Clouds
                if (ImGui::TreeNode("Clouds")) {
                    ImGui::SliderFloat("Coverage", &p.cloudCoverage, 0.0f, 1.0f);
                    ImGui::SliderFloat("Height", &p.cloudHeight, 0.0f, 1.0f);
                    ImGui::SliderFloat("Thickness", &p.cloudThickness, 0.0f, 1.0f);
                    ImGui::DragFloat("Swirl", &p.cloudSwirl, 0.01f, -10.0f, 10.0f);
                    ImGui::ColorEdit3("Cloud Color", glm::value_ptr(p.cloudColor));
                    ImGui::TreePop();
                }

                // Orbits
                if (ImGui::TreeNode("Orbit & Trail")) {
                    std::string currentParent = (p.orbitParentIdx == -1) 
                        ? "None (-1)" 
                        : "Planet " + std::to_string(p.orbitParentIdx);

                    if (ImGui::BeginCombo("Orbit Parent", currentParent.c_str())) {
                        if (ImGui::Selectable("None (-1)", p.orbitParentIdx == -1)) {
                            p.orbitParentIdx = -1;
                        }
                        for (int j = 0; j < static_cast<int>(planets.size()); ++j) {
                            if (j == i) continue;
                            std::string label = "Planet " + std::to_string(j);
                            bool isSelected = (p.orbitParentIdx == j);
                            if (ImGui::Selectable(label.c_str(), isSelected)) {
                                p.orbitParentIdx = j;
                            }
                            if (isSelected) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    ImGui::ColorEdit3("Trail Color", glm::value_ptr(p.trailColor));
                    
                    ImGui::Text("Trail Points: %zu", p.trail.size());
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear Trail")) {
                        p.trail.clear();
                    }
                    ImGui::TreePop();
                }

                // delete button
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.15f, 0.15f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.25f, 0.25f, 1.0f));
                if (ImGui::Button("Delete Planet")) {
                    for (int k = 0; k < static_cast<int>(planets.size()); ++k) {
                        if (planets[k].orbitParentIdx == i) {
                            planets[k].orbitParentIdx = -1;
                        } else if (planets[k].orbitParentIdx > i) {
                            planets[k].orbitParentIdx--;
                        }
                    }
                    planets.erase(planets.begin() + i);
                    --i;
                }
                ImGui::PopStyleColor(2);

                ImGui::Unindent();
            }

            ImGui::PopID();
        }

        ImGui::End();
}
};