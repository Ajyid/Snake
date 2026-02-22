#include <iostream>
#include <thread>
#include <mutex>
#include <termios.h>
#include <unistd.h>
#include <string>
#include <chrono>
#include <cstdlib>
#include <vector>
#include <algorithm>

using namespace std::chrono_literals;

#define FIELDSIZE 20 //Has to be an even integer for the render logic
#define SNAKEBODY 1
#define SNAKEHEAD 2
#define APPLE 3

#define GREEN "\033[38;2;0;128;0m\033[48;2;0;128;0m"
#define RED "\033[38;2;197;15;31m"


typedef struct coord_2d
{
    int x;
    int y;
}coord_2d;

enum move_command
{
    QUIT,
    IDLE,
    UP,
    DOWN,
    RIGHT,
    LEFT,
};

std::mutex keyboardLock;
char keyboard;
std::mutex moveLock;
move_command moveCommand;
std::mutex deathLock;
bool deathState;
std::mutex termiosLock;
termios old;

coord_2d operator*(coord_2d const &lhs, int const &rhs)
{
    return {lhs.x * rhs, lhs.y * rhs};
}

coord_2d operator*(int const &lhs, coord_2d const &rhs)
{
    return rhs * lhs;
}

bool operator==(coord_2d const &lhs, coord_2d const &rhs)
{
    return (lhs.x == rhs.x && lhs.y == rhs.y);
}

char move_to_char(move_command const &lhs)
{
    const char table[6] = {'c', '\0', 'w', 's', 'd', 'a'};

    return table[lhs];
}

move_command char_to_move(char const &lhs)
{
    move_command ret = IDLE;

    switch (lhs)
    {
    case 'c':
        ret = QUIT;
        break;

    case 'w':
        ret = UP;
        break;
    case 's':
        ret = DOWN;
        break;

    case 'a':
        ret = LEFT;
        break;

    case 'd':
        ret = RIGHT;
        break;

    default:
        ret = IDLE;
        break;
    }

    return ret;
}

void startCbreak()
{
    termios raw;

    termiosLock.lock();
    tcgetattr(STDERR_FILENO, &old);
    raw = old;
    termiosLock.unlock();
    raw.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

void exitCbreak()
{
    termiosLock.lock();
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
    termiosLock.unlock();
}

std::vector<std::vector<int>> preRender(std::vector<coord_2d> snake, int score,coord_2d apple)
{
    std::vector<std::vector<int>> field = std::vector<std::vector<int>> (FIELDSIZE, std::vector<int> (FIELDSIZE, 0));

    for(int i = 0; i < score + 1; i++)
    {
        if(i == 0)
        {
            field[snake[i].y][snake[i].x] = SNAKEHEAD;
            continue;
        }

        field[snake[i].y][snake[i].x] = SNAKEBODY;
    }

    std::cout << '\n';
    field[apple.y][apple.x] = APPLE;

    return field;
}

void renderField(std::vector<std::vector<int>> field)
{
    std::string pixel = std::string(reinterpret_cast<const char*> (std::u8string(u8"\u2580").c_str()));
    std::cout << "\033[2J\033[H" << std::flush;
    std::cout << "\033[32;42m" << std::flush;

    for(int i = 0; i < FIELDSIZE / 2; i++)
    {
        for(int j = 0; j < FIELDSIZE; j++)
        {
            // std::cout << "\033[32;42m";
            std::cout << GREEN;

            if(field[i * 2][j] == SNAKEHEAD)
            {
                std::cout << "\033[37m"; //34
            }

            if(field[i * 2 + 1][j] == SNAKEHEAD)
            {
                std::cout << "\033[47m"; //44
            }

            if(field[i * 2][j] == SNAKEBODY)
            {
                std::cout << "\033[36m";
            }

            if(field[i * 2 + 1][j] == SNAKEBODY)
            {
                std::cout << "\033[46m";
            }

            if(field[i * 2][j] == APPLE)
            {
                std::cout << "\033[38;2;150;15;31m";
            }

            if(field[i * 2 + 1][j] == APPLE)
            {
                std::cout << "\033[48;2;150;15;31m";
            }

            std::cout << pixel;
        }

        std::cout << "\033[0m\n";
    }
}

void keyboardIn()
{
    char tmp;

    while(true)
    {
        std::cin >> tmp;
        keyboardLock.lock();
        keyboard = tmp;
        keyboardLock.unlock();
    }
}

void getInput()
{
    move_command tmp;
    char input;
    //std::thread inputThread(keyboardIn);

    while(true)
    {
        deathLock.lock();

        if(deathState == true) 
        {
            tmp = QUIT;
            break;  
        }

        deathLock.unlock();
        std::cin >> input;
        // keyboardLock.lock();
        // input = keyboard;
        // keyboardLock.unlock();
        tmp = char_to_move(input);

        if(tmp == QUIT)
        {
            moveLock.lock();
            moveCommand = QUIT;
            moveLock.unlock();
            std::cout << "Input thread exit sequence\n";
            break;
        }

        if(tmp == UP || tmp == DOWN || tmp == RIGHT || tmp == LEFT)
        {
            moveLock.lock();
            moveCommand = tmp;
            moveLock.unlock();
            continue;
        }
    }

    // inputThread.join();
}

int death(std::vector<coord_2d> snake, int score, coord_2d snakehead)
{
    int dead = 0;

    if(snakehead.x < 0 || snakehead.y < 0 || snakehead.x >= FIELDSIZE || snakehead.y >= FIELDSIZE)
    {
        dead++;
    }

    for(int i = 0; i < score + 1; i++)
    {
        if(snakehead.x == snake[i].x && snakehead.y == snake[i].y)
        {
            dead++;
        }
    }

    return dead;
}

void move()
{
    int score = 0;
    move_command tmp = IDLE;
    move_command move = DOWN;
    int dead = 0;
    std::vector<coord_2d> snake = std::vector<coord_2d>(400, {0, 0});
    coord_2d snakeHead;
    coord_2d apple = {0, 0};

    std::cout << "\033[?25l" << std::flush;

    while(true)
    {
        moveLock.lock();
        tmp = moveCommand;
        moveCommand = IDLE;
        moveLock.unlock();

        if(tmp == QUIT)
        {
            std::cout << "\033[?25h" << std::flush;
            std::cout << "new move exit\n";
            std::cout << "Score: " << score << std::endl;
            break;
        }

        while(std::any_of(snake.begin(), snake.end(), [apple](coord_2d in){return apple.x == in.x && apple.y == in.y;}))
        {
            apple.x = rand() % FIELDSIZE;
            apple.y = rand() % FIELDSIZE;
        }

        if(tmp != IDLE)
        {
            if(!((move == UP && tmp == DOWN) || (move == DOWN && tmp == UP) || (move == RIGHT && tmp == LEFT) || (move == LEFT && tmp == RIGHT)))
            {
                move = tmp;
            }
        }

        switch (move)
        {
            case UP:
                snakeHead.y = snake[0].y - 1;
                snakeHead.x = snake[0].x;
                break;
            
            case DOWN:
                snakeHead.y = snake[0].y + 1;
                snakeHead.x = snake[0].x;
                break;

            case LEFT:
                snakeHead.x = snake[0].x - 1;
                snakeHead.y = snake[0].y;
                break;
            
            case RIGHT:
                snakeHead.x = snake[0].x + 1;
                snakeHead.y = snake[0].y;
                break;

            default:
                break;
        }

        dead = death(snake, score, snakeHead);
        score += (snakeHead.x == apple.x && snakeHead.y == apple.y) ? 1 : 0;

        if(dead)
        {
            deathLock.lock();
            deathState = true;
            deathLock.unlock();
            break;
        }

        for(int i = score; i > 0; i--)
        {
            snake[i] = snake[i - 1];
        }

        snake[0] = snakeHead;
        renderField(preRender(snake, score, apple));
        std::this_thread::sleep_for(100ms);
    }
    
    if(dead)
    {
        std::cout << "Game over!\n";
        std::cout << "Your score: " << score << '\n';
    }
}

void snakeStartup()
{
    startCbreak();
    srand(time(0));
    deathLock.lock();
    deathState = false;
    deathLock.unlock();
    moveLock.lock();
    moveCommand = IDLE;
    moveLock.unlock();
}

void snake()
{
    snakeStartup();

    std::thread inputThread (getInput);
    std::thread renderThread (move);

    renderThread.join();
    inputThread.join();
    exitCbreak();
}

int main()
{
    snake();
}