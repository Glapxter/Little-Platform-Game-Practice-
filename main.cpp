#include <SFML/Graphics.hpp>
#include <vector>
#include <iostream>
#include <algorithm>
#include <cmath>

enum class PlayerState {
    Idle,
    Running,
    Jumping,
    Attacking
};

enum class GameState {
    Playing,
    GameOver
};

// --- Estructura del enemigo ---
struct Enemy {
    sf::RectangleShape shape;
    float minX, maxX;      // límites de patrulla
    float speed;
    int health;
    bool movingRight;
    bool hitRegisteredThisAttack; // evita que un solo ataque le pegue varias veces seguidas

    // --- Disparo a distancia ---
    int shootCooldown;      // frames que faltan para el próximo disparo
    int shootCooldownMax;   // cada cuántos frames dispara

    // --- Feedback visual al recibir golpe ---
    int hitFlashTimer;       // frames restantes del parpadeo blanco

    // --- Animación de muerte ---
    bool isDying;            // true mientras se está encogiendo/desvaneciendo
    int dyingTimer;          // cuenta regresiva de la animación de muerte
    static constexpr int dyingDuration = 20; // frames que dura la animación

    // --- Detección y persecución ---
    float detectionRange;
    bool isChasing;
};

// --- Estructura del proyectil ---
struct Projectile {
    sf::CircleShape shape;
    float velocityX;
    float velocityY;
};

int main() {
    sf::RenderWindow window(sf::VideoMode({1366, 768}), "Platform Game");
    window.setFramerateLimit(60);

    // --- Tamaño del nivel (más ancho que la ventana, para poder explorar) ---
    const float levelWidth = 2400.f;
    const float levelHeight = 600.f; // por ahora sin scroll vertical, mismo alto que la ventana

    sf::RectangleShape player({30.f, 40.f}); //50,50
    player.setFillColor(sf::Color::Red);
    player.setPosition({375.f, 275.f});

    std::vector<sf::RectangleShape> platforms;

    auto makePlatform = [](float x, float y, float w, float h) {
        sf::RectangleShape rect({w, h});
        rect.setPosition({x, y});
        rect.setFillColor(sf::Color::White);
        return rect;
    };

    platforms.push_back(makePlatform(0.f, 550.f, levelWidth, 50.f)); // suelo, ahora del ancho del nivel completo
    platforms.push_back(makePlatform(200.f, 420.f, 150.f, 20.f));
    platforms.push_back(makePlatform(450.f, 320.f, 150.f, 20.f));
    platforms.push_back(makePlatform(750.f, 450.f, 150.f, 20.f));
    platforms.push_back(makePlatform(1050.f, 350.f, 150.f, 20.f));
    platforms.push_back(makePlatform(1400.f, 450.f, 200.f, 20.f));
    platforms.push_back(makePlatform(1750.f, 350.f, 150.f, 20.f));
    platforms.push_back(makePlatform(2050.f, 450.f, 200.f, 20.f));

    // --- La cámara: una "vista" del mismo tamaño que la ventana, que vamos a mover ---
    sf::View gameView(sf::FloatRect({0.f, 0.f}, {800.f, 600.f}));

    float velocityY = 0.f;
    const float gravity = 0.5f;
    const float jumpStrength = -12.f;
    const float speed = 4.f;
    bool isOnGround = false;
    bool facingRight = true;

    PlayerState currentState = PlayerState::Idle;

    bool isAttacking = false;
    const int attackDuration = 15;
    int attackTimer = 0;

    sf::RectangleShape attackHitbox({20.f, 10.f});
    attackHitbox.setFillColor(sf::Color(255, 255, 255, 150));

    // --- Vida del jugador ---
    int playerHealth = 3;
    const int maxPlayerHealth = 3;
    const int invincibilityDuration = 60; // 1 segundo a 60fps
    const int spawnInvincibilityDuration = 90; // 1.5 segundos a 60fps
    int invincibilityTimer = spawnInvincibilityDuration; // invencible al iniciar el juego

    // --- Corazones de vida (representación visual simple con rectángulos) ---
    std::vector<sf::RectangleShape> healthIcons;
    for (int i = 0; i < maxPlayerHealth; i++) {
        sf::RectangleShape heart({25.f, 25.f});
        heart.setPosition({10.f + i * 35.f, 10.f}); // separados 35px entre sí, arriba a la izquierda
        healthIcons.push_back(heart);
    }

    // --- Función para crear un enemigo "de fábrica" (la reusamos al reaparecer) ---
    auto makeEnemy = []() {
        Enemy e;
        e.shape = sf::RectangleShape({30.f, 20.f});
        e.shape.setFillColor(sf::Color::Green);
        e.shape.setPosition({300.f, 510.f});
        e.minX = 300.f;
        e.maxX = 500.f;
        e.speed = 1.5f;
        e.health = 3;
        e.movingRight = true;
        e.hitRegisteredThisAttack = false;
        e.shootCooldownMax = 120;
        e.shootCooldown = e.shootCooldownMax;
        e.hitFlashTimer = 0;
        e.isDying = false;
        e.dyingTimer = 0;
        e.detectionRange = 250.f;
        e.isChasing = false;
        return e;
    };

    std::vector<Enemy> enemies;
    enemies.push_back(makeEnemy());

    std::vector<Projectile> projectiles;
    const float projectileSpeed = 5.f;

    GameState gameState = GameState::Playing;

    // --- Cargar fuente del sistema (Windows trae Arial por defecto) ---
    sf::Font font;
    if (!font.openFromFile("C:/Windows/Fonts/arial.ttf")) {
        std::cout << "No se pudo cargar la fuente. Verificar la ruta.\n";
    }
    //Texto de Game Over (posicion, color, tamano)
    sf::Text gameOverText(font, "GAME OVER", 48);
    gameOverText.setFillColor(sf::Color::White);
    gameOverText.setPosition({1366.f / 2.f - 140.f, 200.f});

    sf::RectangleShape respawnButton({200.f, 60.f});
    respawnButton.setFillColor(sf::Color(70, 70, 70));
    respawnButton.setPosition({1366.f / 2.f - 100.f, 320.f});

    sf::Text respawnText(font, "Reaparecer", 24);
    respawnText.setFillColor(sf::Color::White);
    respawnText.setPosition({1366.f / 2.f - 65.f, 337.f});

    // --- Función para reiniciar el estado del juego (se llama al presionar "Reaparecer") ---
    auto resetGame = [&]() {
        player.setPosition({375.f, 275.f});
        velocityY = 0.f;
        isOnGround = false;
        isAttacking = false;
        attackTimer = 0;
        facingRight = true;
        currentState = PlayerState::Idle;

        playerHealth = maxPlayerHealth;
        invincibilityTimer = spawnInvincibilityDuration; // invencible al reaparecer también

        enemies.clear();
        enemies.push_back(makeEnemy());

        projectiles.clear();

        gameState = GameState::Playing;
    };

    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>())
                window.close();

            if (const auto* mousePressed = event->getIf<sf::Event::MouseButtonPressed>()) {
                if (mousePressed->button == sf::Mouse::Button::Left && gameState == GameState::GameOver) {
                    sf::Vector2f mousePos(static_cast<float>(mousePressed->position.x),
                                          static_cast<float>(mousePressed->position.y));
                    if (respawnButton.getGlobalBounds().contains(mousePos)) {
                        resetGame();
                    }
                }
            }
        }

        if (gameState == GameState::Playing) {

        float moveX = 0.f;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A)) {
            moveX -= speed;
            facingRight = false;
        }
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D)) {
            moveX += speed;
            facingRight = true;
        }

        player.move({moveX, 0.f});

        for (const auto& platform : platforms) {
            if (player.getGlobalBounds().findIntersection(platform.getGlobalBounds())) {
                player.move({-moveX, 0.f});
                break;
            }
        }

        if (player.getPosition().x < 0.f)
            player.setPosition({0.f, player.getPosition().y});
        if (player.getPosition().x + player.getSize().x > levelWidth)
            player.setPosition({levelWidth - player.getSize().x, player.getPosition().y});

        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W) && isOnGround && !isAttacking) {
            velocityY = jumpStrength;
            isOnGround = false;
        }

        velocityY += gravity;
        player.move({0.f, velocityY});
        isOnGround = false;

        for (const auto& platform : platforms) {
            if (player.getGlobalBounds().findIntersection(platform.getGlobalBounds())) {
                if (velocityY > 0) {
                    player.setPosition({player.getPosition().x, platform.getPosition().y - player.getSize().y});
                    isOnGround = true;
                } else if (velocityY < 0) {
                    player.setPosition({player.getPosition().x, platform.getPosition().y + platform.getSize().y});
                }
                velocityY = 0.f;
            }
        }

        // --- Iniciar ataque ---
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Space) && !isAttacking) {
            isAttacking = true;
            attackTimer = attackDuration;
            for (auto& enemy : enemies)
                enemy.hitRegisteredThisAttack = false;
        }

        if (isAttacking) {
            attackTimer--;
            if (attackTimer <= 0) {
                isAttacking = false;
            }
        }

        if (isAttacking) {
            float hitboxX = facingRight
                ? player.getPosition().x + player.getSize().x
                : player.getPosition().x - attackHitbox.getSize().x;
            float hitboxY = player.getPosition().y + 15.f;
            attackHitbox.setPosition({hitboxX, hitboxY});
        }

        // --- Actualizar cada enemigo: detección, persecución/patrulla, disparo, daño ---
        for (auto& enemy : enemies) {

            if (enemy.isDying) {
                enemy.dyingTimer--;

                float progress = static_cast<float>(enemy.dyingTimer) / static_cast<float>(Enemy::dyingDuration);

                float originalSize = 40.f;
                float currentSize = originalSize * progress;
                sf::Vector2f centerBefore = enemy.shape.getPosition() +
                    sf::Vector2f(enemy.shape.getSize().x / 2.f, enemy.shape.getSize().y / 2.f);
                enemy.shape.setSize({currentSize, currentSize});
                enemy.shape.setPosition({centerBefore.x - currentSize / 2.f, centerBefore.y - currentSize / 2.f});

                sf::Color c = enemy.shape.getFillColor();
                c.a = static_cast<std::uint8_t>(255 * progress);
                enemy.shape.setFillColor(c);

                continue;
            }

            // --- Calcular distancia al jugador (para detección) ---
            sf::Vector2f enemyCenterForDetection = enemy.shape.getPosition() +
                sf::Vector2f(enemy.shape.getSize().x / 2.f, enemy.shape.getSize().y / 2.f);
            sf::Vector2f playerCenterForDetection = player.getPosition() +
                sf::Vector2f(player.getSize().x / 2.f, player.getSize().y / 2.f);

            float dx = playerCenterForDetection.x - enemyCenterForDetection.x;
            float dy = playerCenterForDetection.y - enemyCenterForDetection.y;
            float distanceToPlayer = std::sqrt(dx * dx + dy * dy);

            enemy.isChasing = (distanceToPlayer <= enemy.detectionRange);

            if (enemy.isChasing) {
                // --- Perseguir: caminar hacia la posición X del jugador ---
                if (dx > 0.f) {
                    enemy.shape.move({enemy.speed, 0.f});
                    enemy.movingRight = true;
                } else if (dx < 0.f) {
                    enemy.shape.move({-enemy.speed, 0.f});
                    enemy.movingRight = false;
                }
            } else {
                // --- Patrulla normal ---
                if (enemy.movingRight) {
                    enemy.shape.move({enemy.speed, 0.f});
                    if (enemy.shape.getPosition().x + enemy.shape.getSize().x >= enemy.maxX)
                        enemy.movingRight = false;
                } else {
                    enemy.shape.move({-enemy.speed, 0.f});
                    if (enemy.shape.getPosition().x <= enemy.minX)
                        enemy.movingRight = true;
                }
            }

            if (isAttacking && !enemy.hitRegisteredThisAttack) {
                if (attackHitbox.getGlobalBounds().findIntersection(enemy.shape.getGlobalBounds())) {
                    enemy.health--;
                    enemy.hitRegisteredThisAttack = true;
                    enemy.hitFlashTimer = 6;
                    std::cout << "Enemigo golpeado! Vida restante: " << enemy.health << "\n";

                    if (enemy.health <= 0) {
                        enemy.isDying = true;
                        enemy.dyingTimer = Enemy::dyingDuration;
                    }
                }
            }

            if (enemy.hitFlashTimer > 0) {
                enemy.hitFlashTimer--;
                enemy.shape.setFillColor(sf::Color::White);
            } else if (!enemy.isDying) {
                enemy.shape.setFillColor(sf::Color::Green);
            }

            enemy.shootCooldown--;
            if (enemy.shootCooldown <= 0) {
                enemy.shootCooldown = enemy.shootCooldownMax;

                sf::Vector2f enemyCenter = enemy.shape.getPosition() +
                    sf::Vector2f(enemy.shape.getSize().x / 2.f, enemy.shape.getSize().y / 2.f);
                sf::Vector2f playerCenter = player.getPosition() +
                    sf::Vector2f(player.getSize().x / 2.f, player.getSize().y / 2.f);

                sf::Vector2f direction = playerCenter - enemyCenter;
                float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
                if (length != 0.f) {
                    direction.x /= length;
                    direction.y /= length;
                }

                Projectile proj;
                proj.shape = sf::CircleShape(8.f);
                proj.shape.setFillColor(sf::Color(200, 0, 200));
                proj.shape.setPosition(enemyCenter);
                proj.velocityX = direction.x * projectileSpeed;
                proj.velocityY = direction.y * projectileSpeed;
                projectiles.push_back(proj);
            }
        }

        for (auto& proj : projectiles) {
            proj.shape.move({proj.velocityX, proj.velocityY});

            if (invincibilityTimer <= 0 &&
                player.getGlobalBounds().findIntersection(proj.shape.getGlobalBounds())) {
                playerHealth--;
                invincibilityTimer = invincibilityDuration;
                std::cout << "Jugador golpeado por proyectil! Vida restante: " << playerHealth << "\n";
                proj.velocityX = 0.f;
                proj.velocityY = 0.f;
                proj.shape.setPosition({-1000.f, -1000.f});
            }
        }

            float viewLeft = gameView.getCenter().x - gameView.getSize().x / 2.f - 50.f;
            float viewRight = gameView.getCenter().x + gameView.getSize().x / 2.f + 50.f;
            float viewTop = gameView.getCenter().y - gameView.getSize().y / 2.f - 50.f;
            float viewBottom = gameView.getCenter().y + gameView.getSize().y / 2.f + 50.f;

            projectiles.erase(
                std::remove_if(projectiles.begin(), projectiles.end(),
                    [viewLeft, viewRight, viewTop, viewBottom](const Projectile& p) {
                        return p.shape.getPosition().x < viewLeft || p.shape.getPosition().x > viewRight ||
                               p.shape.getPosition().y < viewTop || p.shape.getPosition().y > viewBottom;
                    }),
                projectiles.end()
            );

        enemies.erase(
            std::remove_if(enemies.begin(), enemies.end(),
                [](const Enemy& e) { return e.isDying && e.dyingTimer <= 0; }),
            enemies.end()
        );

        if (invincibilityTimer > 0)
            invincibilityTimer--;

        for (const auto& enemy : enemies) {
            if (!enemy.isDying && invincibilityTimer <= 0 &&
                player.getGlobalBounds().findIntersection(enemy.shape.getGlobalBounds())) {
                playerHealth--;
                invincibilityTimer = invincibilityDuration;
                std::cout << "Jugador golpeado! Vida restante: " << playerHealth << "\n";
                break;
            }
        }

        if (isAttacking) {
            currentState = PlayerState::Attacking;
        } else if (!isOnGround) {
            currentState = PlayerState::Jumping;
        } else if (moveX != 0.f) {
            currentState = PlayerState::Running;
        } else {
            currentState = PlayerState::Idle;
        }

        switch (currentState) {
            case PlayerState::Idle:
                player.setFillColor(sf::Color::Red);
                break;
            case PlayerState::Running:
                player.setFillColor(sf::Color::Yellow);
                break;
            case PlayerState::Jumping:
                player.setFillColor(sf::Color::Cyan);
                break;
            case PlayerState::Attacking:
                player.setFillColor(sf::Color::Magenta);
                break;
        }

        if (invincibilityTimer > 0 && (invincibilityTimer / 5) % 2 == 0) {
            sf::Color c = player.getFillColor();
            c.a = 100;
            player.setFillColor(c);
        }

        for (int i = 0; i < static_cast<int>(healthIcons.size()); i++) {
            if (i < playerHealth)
                healthIcons[i].setFillColor(sf::Color::Red);
            else
                healthIcons[i].setFillColor(sf::Color(60, 60, 60));
        }

        if (playerHealth <= 0) {
            gameState = GameState::GameOver;
        }

        }

        float playerCenterX = player.getPosition().x + player.getSize().x / 2.f;
        float cameraX = playerCenterX;

        float halfViewWidth = gameView.getSize().x / 2.f;
        if (cameraX < halfViewWidth)
            cameraX = halfViewWidth;
        if (cameraX > levelWidth - halfViewWidth)
            cameraX = levelWidth - halfViewWidth;

        gameView.setCenter({cameraX, levelHeight / 2.f});

        window.clear(sf::Color::Black);

        window.setView(gameView);
        for (const auto& platform : platforms)
            window.draw(platform);
        for (const auto& enemy : enemies)
            window.draw(enemy.shape);
        for (const auto& proj : projectiles)
            window.draw(proj.shape);
        window.draw(player);
        if (isAttacking)
            window.draw(attackHitbox);

        window.setView(window.getDefaultView());

        for (const auto& heart : healthIcons)
            window.draw(heart);

        if (gameState == GameState::GameOver) {
            sf::RectangleShape overlay({1366.f, 768.f});
            overlay.setFillColor(sf::Color(0, 0, 0, 180));
            window.draw(overlay);

            window.draw(gameOverText);
            window.draw(respawnButton);
            window.draw(respawnText);
        }

        window.display();
    }

    return 0;
}