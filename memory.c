#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
	#include <windows.h>
#else
	#include <sys/ioctl.h>
	#include <termios.h>
	#include <unistd.h>
#endif

// Constant definitions
#define MEMORY_GRID_SIZE 4
#define MAX_INPUT_LEN 64

// Structured data types
typedef struct {
	int size;
	int **data;
	int **state;
	int discovered_count;
} MemoryGrid;

typedef struct {
    char **items;
    int count;
    int capacity;
    int scroll_offset;
} HistoryBuffer;

typedef struct {
	char buffer[MAX_INPUT_LEN];
	int length;
} InputLine;

// Function declarations
void init_terminal();
void restore_terminal();
int poll_event();
void sleep_ms(int);
void get_terminal_size(int*, int*);

void create_logs();
void add_log(const char *);
void destroy_logs();

void create_input_line();
void handle_event(int);

int is_grid_invalid();
void create_grid();
void init_grid();
void shuffle_grid();
void destroy_grid();
void draw_grid();

int *parse_command(char*);
void play(char*);

void render(int, int);

void init();
void cleanup();

// Global variables
#ifdef _WIN32
	DWORD orig_in_mode = 0;
	DWORD orig_out_mode = 0;
#else
	struct termios orig_termios;
#endif

enum {
    EVT_NONE = 0,
    EVT_SCROLL_UP,
    EVT_SCROLL_DOWN,
    EVT_ENTER,
    EVT_BACKSPACE,
    EVT_QUIT
};

HistoryBuffer history;
InputLine input_line;
MemoryGrid memory_grid;

int mismatch_timer = 0;
int mismatch_x1 = -1, mismatch_y1 = -1;
int mismatch_x2 = -1, mismatch_y2 = -1;

int win_timer = 0;

int running = 1;

int main() {
	init();

	int prev_rows = 0, prev_cols = 0;
	int dirty = 1;

	add_log("Regole del gioco: Inserire due coppie di coordinate (x1, y1), (x2, y2).");
	add_log("I due numeri corrispondente alle coppie scelte verranno scoperti nella griglia.");
	add_log("Se i numeri corrispondono, resteranno scoperti. Altrimenti, verranno ricoperti.");
	add_log("Si vince quando tutte le coppie uguali saranno state scoperte.");

	while (running) {
		int rows, cols;
		get_terminal_size(&rows, &cols);

		if (rows != prev_rows || cols != prev_cols) {
			prev_rows = rows;
			prev_cols = cols;
			dirty = 1;
		}

		if (mismatch_timer > 0) {
    			mismatch_timer -= 16;
    			if (mismatch_timer <= 0) {
        			mismatch_timer = 0;
        			memory_grid.state[mismatch_x1][mismatch_y1] = 0;
        			memory_grid.state[mismatch_x2][mismatch_y2] = 0;
        			dirty = 1;
    			}
		} else if(win_timer > 0) {
			win_timer -= 16;
			if(win_timer <= 0) {
				win_timer = 0;
				handle_event(EVT_QUIT);
			}
		} else {
			int evt = poll_event();
			if (evt != EVT_NONE) {
				handle_event(evt);
				dirty = 1;
			}
		}

		if (dirty) {
			render(rows, cols);
			dirty = 0;
		}

		sleep_ms(16);
	}

	cleanup();
	return 0;
}

// Function definitions
void init_terminal() {
#ifdef _WIN32
	HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	GetConsoleMode(hIn, &orig_in_mode);
	GetConsoleMode(hOut, &orig_out_mode);
	DWORD new_in_mode = orig_in_mode & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
	SetConsoleMode(hIn, new_in_mode);
	SetConsoleMode(hOut, orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
	tcgetattr(STDIN_FILENO, &orig_termios);
	struct termios raw = orig_termios;
	raw.c_lflag &= ~(ICANON | ECHO);
	raw.c_cc[VMIN] = 0;
	raw.c_cc[VTIME] = 0;
	tcsetattr(STDIN_FILENO, TCSANOW, &raw);
#endif

	printf("\033[?1049h\033[?25l\033[2J");
	fflush(stdout);
}

void restore_terminal() {
	printf("\033[?25h\033[?1049l");
	fflush(stdout);
#ifdef _WIN32
	HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	SetConsoleMode(hIn, orig_in_mode);
	SetConsoleMode(hOut, orig_out_mode);
#else
	tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
#endif
}

void sleep_ms(int ms) {
#ifdef _WIN32
	Sleep(ms);
#else
	usleep(ms * 1000);
#endif
}

int poll_event() {
#ifdef _WIN32
	HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
	DWORD num_events;
	GetNumberOfConsoleInputEvents(hIn, &num_events);
	if(num_events != 0) {
		INPUT_RECORD record;
		DWORD read_count;
		while(num_events > 0) {
			ReadConsoleInput(hIn, &record, 1, &read_count);
			if(record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown) {
    				WORD vk = record.Event.KeyEvent.wVirtualKeyCode;
   				char ch = record.Event.KeyEvent.uChar.AsciiChar;
    				switch (vk) {
        				case VK_UP:
						return EVT_SCROLL_UP;
        				case VK_DOWN:
						return EVT_SCROLL_DOWN;
        				case VK_RETURN:
						return EVT_ENTER;
        				case VK_BACK:
						return EVT_BACKSPACE;
        				case VK_ESCAPE:
						return EVT_QUIT;
    				}
    				if (ch >= 32 && ch <= 126) {
        				return (int)ch;
    				}
			}
			num_events--;
		}
	}
	return EVT_NONE;
#else
	char ch;
	if (read(STDIN_FILENO, &ch, 1) <= 0) return EVT_NONE;
	if (ch == '\033') {
		char seq[2];
		if (read(STDIN_FILENO, &seq[0], 1) <= 0) return EVT_QUIT;
		if (read(STDIN_FILENO, &seq[1], 1) <= 0) return EVT_NONE;

		if (seq[0] == '[') {
			if (seq[1] == 'A') return EVT_SCROLL_UP;
			if (seq[1] == 'B') return EVT_SCROLL_DOWN;
		}
		return EVT_NONE;
	}
	if (ch == '\n' || ch == '\r') return EVT_ENTER;
	if (ch == 127 || ch == '\b') return EVT_BACKSPACE;
	if (ch >= 32 && ch <= 126) return (int)ch;
	return EVT_NONE;
#endif
}

void get_terminal_size(int *rows, int *columns) {
#ifdef _WIN32
	CONSOLE_SCREEN_BUFFER_INFO csbi;
	GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
	*columns = csbi.srWindow.Right - csbi.srWindow.Left + 1;
	*rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
#else
	struct winsize w;
	ioctl(1, TIOCGWINSZ, &w);
	*columns = w.ws_col;
	*rows = w.ws_row;
#endif
}

void create_logs() {
	history.capacity = 32;
	history.count = history.scroll_offset = 0;
	history.items = malloc(history.capacity * sizeof(char*));
}

void add_log(const char *message) {
	if(history.count >= history.capacity) {
		// increase allocated memory
		history.capacity *= 2;
		history.items = realloc(history.items, history.capacity * sizeof(char*));
	}
	history.items[history.count] = malloc((strlen(message)+1) * sizeof(char));
	strcpy(history.items[history.count], message);
	history.count++;
	history.scroll_offset = 0;
}

void destroy_logs() {
	for(int i = 0; i < history.count; i++) {
		free(history.items[i]);
		history.items[i] = NULL;
	}
	free(history.items);
	history.items = NULL;
	history.capacity = 0;
	history.count = 0;
	history.scroll_offset = 0;
}

void create_input_line() {
	input_line.length = 0;
	input_line.buffer[0] = '\0';
}

void handle_event(int evt) {
	if(evt == EVT_SCROLL_UP) {
		history.scroll_offset++;
	} else if(evt == EVT_SCROLL_DOWN) {
		if(history.scroll_offset > 0) history.scroll_offset--;
	} else if(evt == EVT_BACKSPACE) {
		if(input_line.length > 0) {
			input_line.length--;
			input_line.buffer[input_line.length] = '\0';
		}
	} else if(evt >= 32 && evt <= 126) {
		if(input_line.length < MAX_INPUT_LEN - 1) {
			input_line.buffer[input_line.length++] = (char)evt;
			input_line.buffer[input_line.length] = '\0';
		}
	} else if(evt == EVT_ENTER) {
		if (input_line.length > 0) {
			add_log(input_line.buffer);
			play(input_line.buffer);
			input_line.length = 0;
			input_line.buffer[0] = '\0';
		}
	} else if(evt == EVT_QUIT) {
		running = 0;
	}
}

void create_grid() {
	memory_grid.size = MEMORY_GRID_SIZE;
	memory_grid.discovered_count = 0;
	memory_grid.data = malloc(memory_grid.size * sizeof(int*));
	memory_grid.state = malloc(memory_grid.size * sizeof(int*));
	for(int i = 0; i < memory_grid.size; i++) {
		*(memory_grid.data + i) = malloc(memory_grid.size * sizeof(int));
		*(memory_grid.state + i) = malloc(memory_grid.size * sizeof(int));
	}
}

int is_grid_invalid() {
	return memory_grid.size == 0 || memory_grid.data == NULL || memory_grid.state == NULL || memory_grid.size % 2 != 0;
}

void destroy_grid() {
	if(is_grid_invalid()) return;
	for(int i = 0; i < memory_grid.size; i++) {
		free(*(memory_grid.data + i));
		free(*(memory_grid.state + i));
		*(memory_grid.data + i) = NULL;
		*(memory_grid.state + i) = NULL;
	}
	free(memory_grid.data);
	free(memory_grid.state);
	memory_grid.size = 0;
	memory_grid.discovered_count = 0;
	memory_grid.data = NULL;
	memory_grid.state = NULL;
}

void init_grid() {
	if(is_grid_invalid()) return;
	int k = 0;
	for(int i = 0; i < (memory_grid.size * memory_grid.size); i++) {
		int quot = i / memory_grid.size;
		int remi = i % memory_grid.size;
		memory_grid.data[quot][remi] = k+1;
		memory_grid.state[quot][remi] = 0;
		if((i+1) % 2 == 0) k++;
	}
}

void shuffle_grid() {
	if(is_grid_invalid()) return;
	int flattened_size = memory_grid.size * memory_grid.size;
	for(int i = 0; i < flattened_size; i++) {
		int rand_i = i + rand() % (flattened_size - i);

		int quot = i / memory_grid.size;
		int remi = i % memory_grid.size;

		int rand_quot = rand_i / memory_grid.size;
		int rand_remi = rand_i % memory_grid.size;

		int temp = memory_grid.data[quot][remi];
		memory_grid.data[quot][remi] = memory_grid.data[rand_quot][rand_remi];
		memory_grid.data[rand_quot][rand_remi] = temp;
	}
}

int *parse_command(char *command) {
	int *coordinates = malloc(4 * sizeof(int));
	for(int i = 0; i < 4; i++) {
		coordinates[i] = -1;
	}
	int index = 0;
    	const char *p = command;
    	while (*p != '\0') {
        	if (isdigit((char)*p) || ((*p == '-' || *p == '+') && isdigit((char)*(p + 1)))) {
            		char *end;
            		long val = strtol(p, &end, 10);
			coordinates[index] = (int)val;
			index++;
			if(index == 4) break;
            		p = end;
        	} else {
			p++;
        	}
    	}
	return coordinates;
}

void play(char *command) {
	if (mismatch_timer > 0) return;

	int *coordinates = parse_command(command);
	int x1 = coordinates[0], y1 = coordinates[1];
	int x2 = coordinates[2], y2 = coordinates[3];

	if(x1 <= 0 || x1 > memory_grid.size || y1 <= 0 || y1 > memory_grid.size) return;
	if(x2 <= 0 || x2 > memory_grid.size || y2 <= 0 || y2 > memory_grid.size) return;
	if(x1 == x2 && y1 == y2) return;

	int s1 = memory_grid.state[x1-1][y1-1];
	int s2 = memory_grid.state[x2-1][y2-1];

	if(s1 || s2) return;

	memory_grid.state[x1-1][y1-1] = 1;
	memory_grid.state[x2-1][y2-1] = 1;
	
	int v1 = memory_grid.data[x1-1][y1-1];
	int v2 = memory_grid.data[x2-1][y2-1];

	if(v1 == v2) {
		add_log("La coppia corrisponde!");
		memory_grid.discovered_count++;
		if(memory_grid.discovered_count == (memory_grid.size * memory_grid.size)/2) {
        		add_log("Hai vinto! Tutte le coppie sono state trovate!");
			win_timer = 2000;
		}
	} else {
		add_log("La coppia non corrisponde...");
    		mismatch_x1 = x1 - 1; mismatch_y1 = y1 - 1;
    		mismatch_x2 = x2 - 1; mismatch_y2 = y2 - 1;
    		mismatch_timer = 2000;
	}
}

void draw_grid() {
	if (is_grid_invalid()) return;

	for (int j = 0; j < memory_grid.size; j++) printf("+====");
	printf("+\033[K\n");

	for (int i = 0; i < memory_grid.size; i++) {
		for (int j = 0; j < memory_grid.size; j++) {
			if (memory_grid.state[i][j]) printf("| %2d ", memory_grid.data[i][j]);
			else printf("|  * ");
		}
		printf("|\033[K\n");

		for (int j = 0; j < memory_grid.size; j++) printf("+====");
		printf("+\033[K\n");
	}
}

void render(int rows, int cols) {
	int grid_height = (memory_grid.size * 2) + 1;
	int grid_width  = (memory_grid.size * 5) + 1;
	printf("\033[1;1H");
	if (rows < grid_height + 3 || cols < grid_width) {
    		printf("Window too small. Please resize.\033[K\033[J");
    		fflush(stdout);
    		return;
	}
	draw_grid();
    	printf("--- Logs ---\033[K\n");
	int top_log_row = grid_height + 2;
	int bottom_log_row = rows - 1;
	int visible_rows = bottom_log_row - top_log_row + 1;

	int max_offset = (history.count > visible_rows) ? (history.count - visible_rows) : 0;
	if (history.scroll_offset > max_offset) {
    		history.scroll_offset = max_offset;
	}

	int end_idx = history.count - history.scroll_offset;
	int start_idx = (end_idx > visible_rows) ? (end_idx - visible_rows) : 0;

	int drawn = 0;
	for (int i = start_idx; i < end_idx; i++) {
    		printf("%.*s\033[K\n", cols - 1, history.items[i]);
    		drawn++;
	}
	while (drawn < visible_rows) {
    		printf("\033[K\n");
    		drawn++;
	}

	printf("> %.*s_\033[K", cols - 4, input_line.buffer);
	fflush(stdout);
}

void init() {
	srand(time(0));
	init_terminal();
	create_logs();
	create_input_line();
	create_grid();
	init_grid();
	shuffle_grid();
}

void cleanup() {
	restore_terminal();
	destroy_logs();
	destroy_grid();
}
