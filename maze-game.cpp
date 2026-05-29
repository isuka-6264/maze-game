// maze_game.cpp
// ===========================================================================
// Волновой алгоритм (алгоритм Ли) — ИНТЕРАКТИВНАЯ ИГРА-ЛАБИРИНТ для терминала.
// Постройте лабиринт с помощью клавиатуры, затем наблюдайте, как BFS заливает
// сетку и трассирует кратчайший путь до выхода.
//
// Работает на Windows, Linux и macOS. Вывод использует ANSI escape-коды
// (современные Windows Terminal / cmd / PowerShell поддерживают их после
// включения режима виртуального терминала при запуске; терминалы Linux/macOS
// поддерживают их по умолчанию). Ввод обёрнут одним заголовком, поэтому
// остальная часть файла платформенно-независима.
//
//   РЕЖИМ ПОСТРОЕНИЯ
//     Стрелки ........... перемещение курсора (отображается белой плиткой)
//     ПРОБЕЛ ............ поставить / убрать стену под курсором
//     S / E ............. установить СТАРТ / ВЫХОД на позиции курсора
//     ENTER ............. запустить волновой алгоритм
//     C / R ............. очистить стены / сбросить всё
//     K / L ............. сохранить / загрузить лабиринт (файл: maze.txt)
//     1 / 2 / 3 / 4 ..... загрузить пример (open / zigzag / spiral / rooms)
//     Q ................. выход
//
//   РЕЖИМ РЕШЕНИЯ (анимированный)
//     1) «волна» распространяется наружу от S; каждая клетка показывает
//        своё расстояние от старта
//     2) кратчайший путь от E обратно прорисовывается жёлтым, шаг за шагом
//     + / - ............. ускорить / замедлить анимацию
//     ПРОБЕЛ ............ пауза с переходом в пошаговый режим
//     A ................. возобновить автоматическую анимацию
//     R / Q ............. вернуться в режим редактирования / выход
//
// Сам алгоритм — обычный BFS: время и память O(R * C).
//
// Сборка: g++ -std=c++17 -O2 -o maze_game maze_game.cpp
//         (или `make`, если используется прилагаемый Makefile)
// Запуск: Windows:        maze_game.exe         или  maze_game.exe 20 40
//         Linux / macOS:  ./maze_game           или  ./maze_game 20 40
// ===========================================================================

#include <iostream>
#include <vector>
#include <queue>
#include <string>
#include <sstream>
#include <fstream>
#include <cstdlib>
#include <algorithm>
#include <limits>
#include <thread>
#include <chrono>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX                     // оставляем std::min / std::max рабочими
  #endif
  #include <windows.h>
  #include <conio.h>
  #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
    #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
  #endif
#else
  #include <unistd.h>
  #include <termios.h>
  #include <sys/select.h>
#endif

using namespace std;

struct Cell { int r, c; };

// ---- Размеры сетки и глобальное состояние ----------------------------------
int R = 12, C = 22;            // размер лабиринта (строки x столбцы) — задаётся при старте

vector<vector<char>> g;        // '.' свободно, '#' стена   (выделяется в initGrid)
vector<vector<int>>  dist;     // расстояния BFS (-1 = не посещено)
vector<vector<int>>  pathIdx;  // позиция вдоль пути
vector<Cell>         path;

int sr, sc;                    // клетка старта
int er, ec;                    // клетка выхода
int cr, cc;                    // курсор построения

int  delayMs   = 60;           // задержка между кадрами в АВТО-режиме (мс)
bool stepMode  = false;        // true = ждать нажатия клавиши на каждом кадре
bool animating = false;        // true во время анимации решения

// 4-направленное движение: вверх, вниз, влево, вправо.
const int DR[4] = {-1, 1, 0, 0};
const int DC[4] = { 0, 0,-1, 1};

// Действия, возвращаемые функциями фаз.
const int ACT_QUIT = 0, ACT_SOLVE = 1, ACT_BUILD = 2;

// ---- Цветовые атрибуты -----------------------------------------------------
// Сохраняем исходную WORD-кодированную палитру для ясности (младший ниббл =
// текст, старший ниббл = фон, в классическом расположении консоли Windows).
// setColor() переводит эти константы в ANSI escape-коды, чтобы одни и те же
// значения работали и в Windows, и в POSIX-терминалах.
#ifndef _WIN32
using WORD = unsigned short;
#endif

const WORD A_FREE   = 0x08;   // тусклая серая точка на чёрном
const WORD A_WALL   = 0x70;   // чёрный на сером  -> сплошная стена
const WORD A_START  = 0xAF;   // белый на зелёном
const WORD A_EXIT   = 0xCF;   // белый на красном
const WORD A_PATH   = 0xE0;   // чёрный на жёлтом -> маршрут
const WORD A_CURSOR = 0xF0;   // чёрный на белом  -> курсор построения
const WORD A_TEXT   = 0x0B;   // ярко-голубой текст статуса
const WORD A_TITLE  = 0x0E;   // жёлтый заголовок
const WORD A_RESET  = 0x07;   // обычный серый

// ---- Консольные помощники (ANSI) -------------------------------------------
WORD currentAttr = (WORD)-1;              // маркер: первый setColor сработает

// Индекс цвета в атрибуте консоли Windows -> базовый номер цвета ANSI.
// Порядок Windows: 0=чёрный,1=синий,2=зелёный,3=голубой,4=красный,5=пурпурный,6=жёлтый,7=белый
// Порядок ANSI:    0=чёрный,1=красный,2=зелёный,3=жёлтый,4=синий,5=пурпурный,6=голубой,7=белый
static const int winToAnsi[8] = {0, 4, 2, 6, 1, 5, 3, 7};

// Сбрасываем буферизованный текст под СТАРЫМ атрибутом перед переключением и
// пропускаем работу, если атрибут не изменился. Один сброс на смену цвета,
// а не один на каждый символ.
void setColor(WORD a) {
    if (a == currentAttr) return;
    cout.flush();
    int fg = a & 0x0F, bg = (a >> 4) & 0x0F;
    int fgCode = ((fg & 8) ? 90 : 30) + winToAnsi[fg & 7];
    int bgCode = ((bg & 8) ? 100 : 40) + winToAnsi[bg & 7];
    cout << "\x1b[" << fgCode << ';' << bgCode << 'm';
    currentAttr = a;
}

// Позиция курсора в ANSI — 1-индексная (row;col). Принимаем (x=col, y=row), 0-индексные.
void gotoxy(int x, int y) {
    cout.flush();
    cout << "\x1b[" << (y + 1) << ';' << (x + 1) << 'H';
}

void setCursorVisible(bool v) {
    cout << (v ? "\x1b[?25h" : "\x1b[?25l");
    cout.flush();
}

// Полная очистка буфера консоли. Вызывается при изменении размера лабиринта,
// чтобы при загрузке меньшего лабиринта не оставалось следов большего
// (а также устаревшего нижнего колонтитула).
void clearScreen() {
    cout << "\x1b[2J\x1b[H";              // очистить экран, переместить курсор в начало
    cout.flush();
}

// Пауза, работающая на любой платформе без подключения <windows.h> в точке вызова.
void sleepMs(int ms) {
    this_thread::sleep_for(chrono::milliseconds(ms));
}

// ---- Кросс-платформенный ввод с клавиатуры ---------------------------------
// Остальная часть игры вызывает keyReady() / getKey() и не знает о платформе.
// (Мы намеренно избегаем имени `kbhit`, потому что <conio.h> в MinGW объявляет
// устаревший `kbhit()` своей версии и они бы конфликтовали.)
// Стрелки возвращаются константами KEY_* ниже (выбраны выше диапазона ASCII,
// чтобы не пересекаться с обычными символами).
const int KEY_NONE  = -1;
const int KEY_ENTER = 13;
const int KEY_UP    = 1001;
const int KEY_DOWN  = 1002;
const int KEY_LEFT  = 1003;
const int KEY_RIGHT = 1004;

#ifdef _WIN32

bool keyReady() { return _kbhit() != 0; }

int getKey() {
    int ch = _getch();
    if (ch == 0 || ch == 224) {                       // префикс расширенной клавиши
        int code = _getch();
        switch (code) {
            case 72: return KEY_UP;
            case 80: return KEY_DOWN;
            case 75: return KEY_LEFT;
            case 77: return KEY_RIGHT;
            default: return KEY_NONE;
        }
    }
    return ch;
}

// Включаем обработку виртуального терминала, чтобы выводимые нами ANSI-коды
// действительно интерпретировались консолью Windows.
void enableAnsi() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode))
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

// Windows не требует «сырого» режима: _getch уже читает один нажатый символ
// без эха и без ожидания Enter.
void enableRawInput() {}

#else  // ---------------- POSIX (Linux / macOS) -------------------------------

static termios origTerm;
static bool    rawSet = false;

void restoreTerm() {
    if (rawSet) {
        tcsetattr(STDIN_FILENO, TCSANOW, &origTerm);
        rawSet = false;
    }
    cout << "\x1b[?25h" << flush;                     // гарантируем видимость курсора
}

// Переводим терминал в режим «по одному байту, без эха». atexit и обработчик
// сигналов восстанавливают исходные настройки, даже если программу прервали.
void enableRawInput() {
    if (rawSet) return;
    if (tcgetattr(STDIN_FILENO, &origTerm) != 0) return;
    termios t = origTerm;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN]  = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &t) != 0) return;
    rawSet = true;
    atexit(restoreTerm);
}

void enableAnsi() {}                                   // POSIX-терминалы уже умеют

// Готов ли хотя бы один байт к чтению из stdin прямо сейчас?
bool keyReady() {
    fd_set fds; FD_ZERO(&fds); FD_SET(STDIN_FILENO, &fds);
    timeval tv{0, 0};
    return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0;
}

static int readByte() {
    unsigned char c;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    return (n == 1) ? (int)c : KEY_NONE;
}

// Читаем одно нажатие клавиши. Распознаём стандартные последовательности
// ESC [ A/B/C/D для стрелок. Одиночный ESC (без продолжения за 50 мс)
// возвращается как 27, чтобы вызывающий код мог трактовать его как Escape.
int getKey() {
    int ch = readByte();
    if (ch != 0x1b) return ch;
    fd_set fds; FD_ZERO(&fds); FD_SET(STDIN_FILENO, &fds);
    timeval tv{0, 50 * 1000};                         // 50 мс паузы
    if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0) return 27;
    int b1 = readByte();
    if (b1 != '[') return 27;
    int b2 = readByte();
    switch (b2) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        default:  return KEY_NONE;
    }
}

#endif

// Окружаем игровое поле сплошной стеной, чтобы лабиринт был полностью закрыт.
void addBorder() {
    for (int c = 0; c < C; ++c) { g[0][c] = '#'; g[R - 1][c] = '#'; }
    for (int r = 0; r < R; ++r) { g[r][0] = '#'; g[r][C - 1] = '#'; }
}

// Выделяем сетку текущего размера R x C, расставляем старт/выход/курсор и
// закрываем границу. Вызывается при запуске и при каждом изменении размера.
void initGrid() {
    g.assign(R, vector<char>(C, '.'));
    dist.assign(R, vector<int>(C, -1));
    pathIdx.assign(R, vector<int>(C, -1));
    sr = 1;     sc = 1;
    er = R - 2; ec = C - 2;
    cr = 1;     cc = 1;
    addBorder();
}

// Дополняем (или обрезаем) строку статуса так, чтобы она полностью перекрывала
// то, что было на этой строке ранее. Ширина следует за шириной лабиринта
// (3 символа отступа + 2 символа на клетку), нижняя граница — 72.
string pad(string s, int w = 0) {
    if (w <= 0) w = max(72, 3 + 2 * C);
    if ((int)s.size() < w)      s.append(w - s.size(), ' ');
    else if ((int)s.size() > w) s.resize(w);
    return s;
}

// Пауза между кадрами анимации.
//   АВТО-режим: ждём `delayMs`, реагируя на +/- (скорость), ПРОБЕЛ
//               (переход в пошаговый режим) и Q (выход).
//   ПОШАГОВЫЙ режим: блокируемся до нажатия ПРОБЕЛ (следующий кадр),
//               A (возврат в АВТО), +/- (скорость) или Q (выход).
// Возвращает false, если пользователь запросил выход.
bool frameWait() {
    if (!stepMode) {
        for (int waited = 0; waited < delayMs; waited += 8) {
            if (keyReady()) {
                int ch = getKey();
                if      (ch == '+' || ch == '=') delayMs = max(0,   delayMs - 15);
                else if (ch == '-' || ch == '_') delayMs = min(500, delayMs + 15);
                else if (ch == ' ')              { stepMode = true; return true; }
                else if (ch == 'q' || ch == 'Q') return false;
            }
            sleepMs(8);
        }
        return true;
    }
    while (true) {                                   // ПОШАГОВЫЙ режим: ждём решения
        int ch = getKey();
        if      (ch == KEY_NONE)         return false;
        else if (ch == ' ')              return true;            // следующий кадр
        else if (ch == 'a' || ch == 'A') { stepMode = false; return true; }
        else if (ch == '+' || ch == '=') delayMs = max(0,   delayMs - 15);
        else if (ch == '-' || ch == '_') delayMs = min(500, delayMs + 15);
        else if (ch == 'q' || ch == 'Q') return false;
    }
}

// Сохраняем текущий лабиринт (с S и E внутри) в человекочитаемый текстовый файл.
bool saveMaze(const string& fname) {
    ofstream f(fname);
    if (!f) return false;
    f << R << " " << C << "\n";
    for (int r = 0; r < R; ++r) {
        for (int c = 0; c < C; ++c) {
            if      (r == sr && c == sc) f << 'S';
            else if (r == er && c == ec) f << 'E';
            else                         f << g[r][c];
        }
        f << "\n";
    }
    return f.good();                                   // сообщаем об ошибках записи
}

// Загружаем лабиринт из текстового файла, изменяя размер сетки под него.
bool loadMaze(const string& fname) {
    ifstream f(fname);
    if (!f) return false;
    int nr, nc;
    if (!(f >> nr >> nc)) return false;
    if (nr < 5 || nr > 30 || nc < 5 || nc > 48) return false;   // отклоняем; обрезка
                                                                 // сместила бы строки
    f.ignore(numeric_limits<streamsize>::max(), '\n');           // безопасный пропуск к след. строке (CRLF)

    vector<string> rows;
    string line;
    while ((int)rows.size() < nr && getline(f, line)) rows.push_back(line);
    if ((int)rows.size() < nr) return false;         // файл слишком короткий

    R = nr; C = nc;
    g.assign(R, vector<char>(C, '.'));
    dist.assign(R, vector<int>(C, -1));
    pathIdx.assign(R, vector<int>(C, -1));
    sr = 1; sc = 1; er = R - 2; ec = C - 2;          // запасные значения, если S/E отсутствуют
    for (int r = 0; r < R; ++r)
        for (int c = 0; c < C; ++c) {
            char ch = (c < (int)rows[r].size()) ? rows[r][c] : '.';
            if      (ch == 'S') { sr = r; sc = c; }
            else if (ch == 'E') { er = r; ec = c; }
            else if (ch == '#') g[r][c] = '#';
        }
    sr = max(1, min(sr, R - 2)); sc = max(1, min(sc, C - 2));   // оставляем внутри границы
    er = max(1, min(er, R - 2)); ec = max(1, min(ec, C - 2));
    cr = 1; cc = 1;
    addBorder();
    return true;
}

// Перерисовываем весь экран. Мы всегда начинаем с (0,0) и переписываем
// одну и ту же область каждый кадр — отсюда отсутствие мерцания.
void render(bool building, int reveal, int pathReveal, const string& status) {
    static int prevR = -1, prevC = -1;
    if (R != prevR || C != prevC) { clearScreen(); prevR = R; prevC = C; }
    gotoxy(0, 0);
    setColor(A_TITLE);
    cout << "  WAVE ALGORITHM - INTERACTIVE MAZE\n\n";
    setColor(A_RESET);

    for (int r = 0; r < R; ++r) {
        cout << "   ";                                  // левый отступ
        for (int c = 0; c < C; ++c) {
            bool isStart = (r == sr && c == sc);
            bool isExit  = (r == er && c == ec);
            bool isWall  = (g[r][c] == '#');
            bool onPath  = (!building && pathReveal > 0 &&
                            pathIdx[r][c] >= 0 && pathIdx[r][c] < pathReveal);

            // Дошла ли волна до этой клетки? Используется ниже, чтобы наложить
            // номер расстояния и на старт/выход — чтобы «0» на S был виден.
            bool waveHere = (!building && reveal >= 0 &&
                             dist[r][c] >= 0 && dist[r][c] <= reveal);
            auto distTxt = [](int d) -> string {
                if (d > 99) return "++";
                string n = to_string(d);
                return (n.size() == 1) ? " " + n : n;
            };

            WORD attr; string txt;
            if      (onPath && !isStart && !isExit) { attr = A_PATH;  txt = " *"; }
            else if (isStart) { attr = A_START; txt = waveHere ? distTxt(dist[r][c]) : " S"; }
            else if (isExit)  { attr = A_EXIT;  txt = waveHere ? distTxt(dist[r][c]) : " E"; }
            else if (isWall)                        { attr = A_WALL;  txt = "##"; }
            else if (waveHere) {
                int d = dist[r][c];
                attr = (d % 2 == 0) ? 0x1F : 0x9F;      // двухцветные кольца ряби
                txt  = distTxt(d);
            }
            else                                    { attr = A_FREE;  txt = " ."; }

            if (building && r == cr && c == cc) attr = A_CURSOR;  // подсветка курсора

            setColor(attr);
            cout << txt;
        }
        setColor(A_RESET);
        cout << "\n";
    }

    setColor(A_RESET);
    cout << "\n";
    setColor(A_TEXT);
    cout << pad("  " + status) << "\n";
    setColor(A_RESET);
    if (building) {
        cout << pad("  Move: arrows   SPACE: wall   S: start   E: exit") << "\n";
        cout << pad("  ENTER solve  C clear  R reset  K/L save/load  1-4 examples  Q quit") << "\n";
    } else if (animating) {
        string hud = stepMode
            ? "  [STEP]  SPACE: next frame   A: auto   +/-: speed   Q: quit"
            : "  [AUTO " + to_string(delayMs) + "ms]   +/-: speed   SPACE: pause   Q: quit";
        cout << pad(hud) << "\n";
        cout << pad("")  << "\n";
    } else {
        cout << pad("") << "\n";
        cout << pad("") << "\n";
    }
    cout.flush();                        // убедимся, что кадр на экране
                                         // до следующего getKey / sleepMs
}

// ---- Фаза построения: редактируем лабиринт до решения или выхода. ----------
int buildPhase() {
    for (auto& row : dist)    fill(row.begin(), row.end(), -1);   // очистка старого решения
    for (auto& row : pathIdx) fill(row.begin(), row.end(), -1);

    const string prompt = "Build your maze, then press ENTER to solve.";
    string msg = prompt;

    while (true) {
        render(true, -1, 0, msg);
        int ch = getKey();
        if (ch == KEY_NONE) return ACT_QUIT;           // защита EOF (неинтерактивный запуск)
        msg = prompt;                                  // сбрасываем временное сообщение

        if      (ch == KEY_UP    && cr > 1)     --cr;  // остаёмся внутри границы
        else if (ch == KEY_DOWN  && cr < R - 2) ++cr;
        else if (ch == KEY_LEFT  && cc > 1)     --cc;
        else if (ch == KEY_RIGHT && cc < C - 2) ++cc;
        else {
            switch (ch) {
                case ' ':                              // переключаем стену
                    if (!((cr == sr && cc == sc) || (cr == er && cc == ec)))
                        g[cr][cc] = (g[cr][cc] == '#') ? '.' : '#';
                    break;
                case 's': case 'S':                    // переместить старт сюда
                    if (!(cr == er && cc == ec)) { g[cr][cc] = '.'; sr = cr; sc = cc; }
                    break;
                case 'e': case 'E':                    // переместить выход сюда
                    if (!(cr == sr && cc == sc)) { g[cr][cc] = '.'; er = cr; ec = cc; }
                    break;
                case 'c': case 'C':                    // очистить внутренние стены
                    for (auto& row : g) for (auto& x : row) if (x == '#') x = '.';
                    addBorder();                       // сохраняем внешнюю границу
                    break;
                case 'r': case 'R':                    // сбросить всё
                    for (auto& row : g) for (auto& x : row) x = '.';
                    addBorder();                       // пересоздаём границу
                    sr = 1; sc = 1; er = R - 2; ec = C - 2; cr = 1; cc = 1;
                    break;
                case 'k': case 'K':                    // сохранить лабиринт в файл
                    msg = saveMaze("maze.txt") ? "Saved to maze.txt"
                                               : "Could not write maze.txt";
                    break;
                case 'l': case 'L':                    // загрузить лабиринт из файла
                    msg = loadMaze("maze.txt") ? "Loaded maze.txt"
                                               : "maze.txt not found";
                    break;
                case '1':                              // встроенные примеры
                    msg = loadMaze("maze_open.txt")   ? "Loaded example: open"
                                                      : "maze_open.txt not found";
                    break;
                case '2':
                    msg = loadMaze("maze_zigzag.txt") ? "Loaded example: zigzag"
                                                      : "maze_zigzag.txt not found";
                    break;
                case '3':
                    msg = loadMaze("maze_spiral.txt") ? "Loaded example: spiral"
                                                      : "maze_spiral.txt not found";
                    break;
                case '4':
                    msg = loadMaze("maze_rooms.txt")  ? "Loaded example: rooms"
                                                      : "maze_rooms.txt not found";
                    break;
                case 13:  return ACT_SOLVE;            // Enter
                case 'q': case 'Q': return ACT_QUIT;
            }
        }
    }
}

// ---- Фаза решения: заливка BFS + анимированный путь. -----------------------
int solvePhase() {
    animating = false;

    // Шаг A: BFS от старта («волна»).
    for (auto& row : dist) fill(row.begin(), row.end(), -1);
    queue<Cell> q;
    dist[sr][sc] = 0;
    q.push({sr, sc});
    while (!q.empty()) {
        Cell cur = q.front(); q.pop();
        for (int k = 0; k < 4; ++k) {
            int nr = cur.r + DR[k], nc = cur.c + DC[k];
            if (nr < 0 || nr >= R || nc < 0 || nc >= C) continue;
            if (g[nr][nc] == '#') continue;            // через стены не пройти
            if (dist[nr][nc] != -1) continue;          // уже в более ранней волне
            dist[nr][nc] = dist[cur.r][cur.c] + 1;
            q.push({nr, nc});
        }
    }

    int target = dist[er][ec];
    for (auto& row : pathIdx) fill(row.begin(), row.end(), -1);

    if (target < 0) {                                  // выход замурован
        render(false, -1, 0, "No path to the exit!   R: edit   Q: quit");
        while (true) { int ch = getKey();
            if (ch == 'r' || ch == 'R') return ACT_BUILD;
            if (ch == 'q' || ch == 'Q' || ch == KEY_NONE) return ACT_QUIT; }
    }

    // Шаг B: анимируем распространение волны, по одному кольцу на кадр.
    animating = true;
    for (int reveal = 0; reveal <= target; ++reveal) {
        render(false, reveal, 0, "Wave spreading...  distance " + to_string(reveal));
        if (!frameWait()) return ACT_QUIT;
    }

    // Шаг C: идём назад от E к S, каждый раз шагая в клетку с расстоянием-1.
    // `guard` ограничивает цикл, чтобы несогласованная матрица dist не подвесила нас.
    path.clear();
    Cell cur = {er, ec};
    int guard = R * C + 1;
    while (!(cur.r == sr && cur.c == sc) && guard-- > 0) {
        path.push_back(cur);
        bool stepped = false;
        for (int k = 0; k < 4; ++k) {
            int nr = cur.r + DR[k], nc = cur.c + DC[k];
            if (nr < 0 || nr >= R || nc < 0 || nc >= C) continue;
            if (dist[nr][nc] == dist[cur.r][cur.c] - 1) {
                cur = {nr, nc}; stepped = true; break;
            }
        }
        if (!stepped) break;                           // защитная ветвь: не должна срабатывать
    }
    path.push_back({sr, sc});
    reverse(path.begin(), path.end());                 // теперь идёт от старта к выходу
    for (int i = 0; i < (int)path.size(); ++i) pathIdx[path[i].r][path[i].c] = i;

    // Анимируем прорисовку пути.
    for (int k = 1; k <= (int)path.size(); ++k) {
        render(false, target, k, "Tracing shortest path...");
        if (!frameWait()) return ACT_QUIT;
    }

    animating = false;
    render(false, target, (int)path.size(),
           "Solved! Shortest path = " + to_string(target) + " steps.   R: edit   Q: quit");

    while (true) { int ch = getKey();
        if (ch == 'r' || ch == 'R') return ACT_BUILD;
        if (ch == 'q' || ch == 'Q' || ch == KEY_NONE) return ACT_QUIT; }
}

int main(int argc, char** argv) {
    // Размер лабиринта можно задать в командной строке:  maze_game.exe [rows] [cols]
    if (argc >= 2) R = atoi(argv[1]);
    if (argc >= 3) C = atoi(argv[2]);

    // ...иначе спрашиваем один раз (Enter — принять размер по умолчанию).
    if (argc < 3) {
        cout << "Maze size as \"rows cols\" (e.g. 12 22), or press Enter for "
             << R << " " << C << ": ";
        string line;
        getline(cin, line);
        istringstream iss(line);
        int rr = 0, kk = 0;                          // безопасные значения, если парсинг не удастся
        if (iss >> rr) R = rr;
        if (iss >> kk) C = kk;
    }
    R = max(5, min(R, 30));          // ограничиваем удобным для консоли диапазоном
    C = max(5, min(C, 48));

    // Здесь важен порядок. На POSIX нужно дождаться завершения вопроса getline
    // выше и только потом переключать терминал в «сырой» режим, иначе
    // редактирование строки и Enter не работали бы в этом вопросе.
    enableAnsi();                    // режим VT в Windows; пусто в POSIX
    enableRawInput();                // termios raw в POSIX; пусто в Windows
    setCursorVisible(false);
    clearScreen();

    initGrid();                      // выделяем сетку и закрываем границу

    while (true) {
        if (buildPhase() == ACT_QUIT) break;
        if (solvePhase() == ACT_QUIT) break;
    }

    setColor(A_RESET);
    setCursorVisible(true);
    clearScreen();
    cout << "Thanks for playing!\n";
    return 0;
}
