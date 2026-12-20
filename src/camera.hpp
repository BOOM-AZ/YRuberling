class Camera {
public:
    glm::dvec3 position = glm::dvec3(50000.0, 130000.0, 1000.0);
    glm::quat rotation = glm::quat(glm::radians(glm::vec3(0.0f, 0.0f, 0.0f)));

    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 front = glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 right = glm::vec3(1.0f, 0.0f, 0.0f);

    glm::quat upOrientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

    glm::mat4 view = glm::mat4(1.0f);

    float pitch = 0.0f;
    float yaw = 0.0f;

    float sensitivity = 0.25f;

    float near = 0.1f; 
    float far  = 1000000.0f;

    float fov = 80.0f;

    //
    void rotateCamera(glm::vec3 degrees) {
        yaw += -degrees.x * sensitivity;
        pitch += -degrees.y * sensitivity;
        pitch = glm::clamp(pitch, -89.9f, 89.9f);

        glm::quat qYaw = glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::quat qPitch = glm::angleAxis(glm::radians(pitch), glm::vec3(1.0f, 0.0f, 0.0f));

        rotation = glm::normalize(upOrientation * qYaw * qPitch);
    }

    void updateCamera(GLFWwindow *window, const glm::dvec2 deltaMouse, const double dt, ImGuiIO& io) {
        if (!io.WantCaptureMouse) {
            if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            }
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
        }

        // update camera vectors
        front = rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        right = rotation * glm::vec3(1.0f, 0.0f, 0.0f);

        if (!io.WantCaptureKeyboard) {
            // update camera position
            glm::dvec3 walkDirection = glm::vec3(0.0f);

            if (glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED) {
                rotateCamera(glm::vec3(deltaMouse.x, deltaMouse.y, 0.0f));

                if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
                    walkDirection += front;
                }

                if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
                    walkDirection += -right;
                }

                if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
                    walkDirection += -front;
                }

                if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
                    walkDirection += right;
                }

                if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
                    walkDirection += up;
                }

                if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
                    walkDirection += -up;
                }

            } else {
                rotateCamera(glm::vec3(0.0f));
            }

            if (glm::dot(walkDirection, walkDirection) != 0.0f) {
                walkDirection = glm::normalize(walkDirection);

                bool sprint_reg = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
                bool sprint_mod = glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS && glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;

                double m = 50.0;
                
                if (sprint_reg)
                {
                    m = 500.0;
                }
                if (sprint_mod)
                {
                    m = 50000.0;
                }

                position += walkDirection * dt * m;
            }
        }
        
        // update the camera's view
        glm::vec3 cameraUp = rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        view = glm::lookAt(
            (glm::vec3)position,
            front + (glm::vec3)position,
            cameraUp
        );
    }

    void updateSurfaceAlignment(glm::vec3 newPosition, glm::vec3 sphereCenter) {
        glm::dvec3 diff = newPosition - sphereCenter;
        if (glm::length(diff) < 1e-6) return;

        glm::vec3 currentUp = upOrientation * glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 targetUp = glm::normalize(newPosition - sphereCenter);

        glm::quat deltaAlign = glm::quat(currentUp, targetUp);
        upOrientation = glm::normalize(deltaAlign * upOrientation);
        up = upOrientation * glm::vec3(0.0f, 1.0f, 0.0f);
    }

private:
};