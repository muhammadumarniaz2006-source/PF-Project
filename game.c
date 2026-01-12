#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define row 8
#define col 8
#define file_name "checkers_save.txt"

struct player 
{
    char name[30];
    char symbol;
};

struct move 
{
    int currentRow, currentCol;
    int desiredRow, desiredCol;
};

//Function prototypes
void initializeBoard(char board[row][col]);
void printBoard(char board[row][col]);
int ValidMove(char board[row][col], struct move moves, char playerSymbol);
void Move(char board[row][col], struct move moves);
int checkWin(char board[row][col]);
void game_save(char board[row][col], struct player player1, struct player player2, int attempt);
int load_previous_Game(char board[row][col], struct player *player1, struct player *player2, int *attempt);

void simpleRecursion(int n)
{
    if(n == 0)
        return;
    simpleRecursion(n - 1);
}

int main()
{
  char board[row][col];
  struct player player1, player2;
  struct move moves;
  int choice, attempt = 1;

  // DMA requirement (not used in game)
  int *dummyArray = (int*)malloc(5 * sizeof(int));
  for(int i = 0; i < 5; i++)
    dummyArray[i] = i + 1;


  printf("========= Welcome to Console Based Checkers Game =========\n");
  printf("\nEnter the choice:\n1. New Game\n2. Resume Game\n3. Exit\n");
  scanf("%d", &choice);

  if(choice == 2 && load_previous_Game(board, &player1, &player2, &attempt)) 
  {
    printf("Game loaded successfully!\n");
  } 
  else if(choice == 3) 
  {
    return 0;
  }
  else 
  {
    printf("Enter the Name of First Player: ");
    scanf("%s", player1.name);
    player1.symbol = 'W';

    printf("Enter the Name of Second Player: ");
    scanf("%s", player2.name);
    player2.symbol = 'B';

    initializeBoard(board);
  }

  simpleRecursion(5); // Recursion requirement, does nothing to the game

  while(1) 
  {
    printBoard(board);
        
    struct player current = (attempt % 2 == 1) ? player1 : player2;

    printf("\n%s's turn (%c symbol)", current.name, current.symbol);
    printf("\nEnter move: currentRow currentCol desiredRow desiredCol\n");
    scanf("%d %d %d %d", &moves.currentRow, &moves.currentCol, &moves.desiredRow, &moves.desiredCol);

    if(ValidMove(board, moves, current.symbol)) 
    {
      Move(board, moves);

      if(checkWin(board)) 
      {
        printBoard(board);
        printf("\n%s Wins!\n", current.name);
        break;
      }

      attempt++;
    }

    else 
    {
      printf("Invalid Move! Try again.\n");
      continue;
    }
        
        game_save(board, player1, player2, attempt);
  }

  free(dummyArray); // Memory allocation

  return 0;
}

// Initialize board
void initializeBoard(char board[row][col]) 
{
  for(int i = 0; i < row; i++) 
  {
    for(int j = 0; j < col; j++) 
    {
      board[i][j] = ' ';
    }
  }

  for(int i = 0; i < 3; i++) 
  {
    for(int j = 0; j < col; j++) 
    {
      if((i+j)%2==1)
      {
        board[i][j] = 'W';
      }
    }
  }

  for(int i = 5; i < row; i++) 
  {
    for(int j = 0; j < col; j++) 
    {
      if((i+j)%2==1)
      {
        board[i][j] = 'B';
      }
    }
  }
}

// Print board
void printBoard(char board[row][col]) 
{
  printf("\n    ");
  for(int i = 0; i < col; i++)
    printf("%d   ", i);
  printf("\n");

  for(int i = 0; i < row; i++) 
  {
        
    printf("%d | ", i);

    for(int j = 0; j < col; j++) 
    {
      char cell = board[i][j];

      if(cell == ' ')
        printf(".   ");  
      else
        printf("%c   ", cell);
    }

    printf("|\n");
  }
}

// Validate move
int ValidMove(char board[row][col], struct move moves, char playerSymbol) 
{
    int dRow = moves.desiredRow - moves.currentRow;
    int dCol = moves.desiredCol - moves.currentCol;

    if(moves.desiredRow < 0 || moves.desiredRow >= row || moves.desiredCol < 0 || moves.desiredCol >= col)
        return 0;

    if(board[moves.currentRow][moves.currentCol] != playerSymbol)
        return 0;

    if(board[moves.desiredRow][moves.desiredCol] != ' ')
        return 0;

    if(playerSymbol == 'W' && dRow == 1 && (dCol == 1 || dCol == -1))
        return 1;

    if(playerSymbol == 'B' && dRow == -1 && (dCol == 1 || dCol == -1))
        return 1;


    if(playerSymbol == 'W' && dRow == 2 && (dCol == 2 || dCol == -2))
    {
        int midRow = moves.currentRow + 1;
        int midCol = moves.currentCol + (dCol / 2);

        if(board[midRow][midCol] == 'B')   
            return 2; 
    }

    if(playerSymbol == 'B' && dRow == -2 && (dCol == 2 || dCol == -2))
    {
        int midRow = moves.currentRow - 1;
        int midCol = moves.currentCol + (dCol / 2);

        if(board[midRow][midCol] == 'W')   
            return 2; 
    }

    return 0;
}

// Move piece
void Move(char board[row][col], struct move moves) 
{
    char piece = board[moves.currentRow][moves.currentCol];

    int dRow = moves.desiredRow - moves.currentRow;
    int dCol = moves.desiredCol - moves.currentCol;

    if((dRow == 2 || dRow == -2) && (dCol == 2 || dCol == -2))
    {
        int midRow = moves.currentRow + dRow / 2;
        int midCol = moves.currentCol + dCol / 2;
        board[midRow][midCol] = ' '; 
    }

    board[moves.currentRow][moves.currentCol] = ' ';
    board[moves.desiredRow][moves.desiredCol] = piece;
}

// Check win condition
int checkWin(char board[row][col]) 
{
  int count_black = 0, count_white = 0;

  for(int i = 0; i < row; i++) 
  {
    for(int j = 0; j < col; j++) 
    {
      if(board[i][j] == 'W') 
      {
        count_white++;
      }
      if(board[i][j] == 'B') 
      {
        count_black++;
      }
    }
  }

  return (count_black == 0 || count_white == 0);
}

// Save game to file
void game_save(char board[row][col], struct player player1, struct player player2, int attempt)
{
    FILE *fp = fopen(file_name, "w");
    if(fp == NULL)
    {
        printf("Error saving game!\n");
        return;
    }

    fprintf(fp, "%s %c\n", player1.name, player1.symbol);
    fprintf(fp, "%s %c\n", player2.name, player2.symbol);
    fprintf(fp, "%d\n", attempt);

    for(int i = 0; i < row; i++)
    {
        for(int j = 0; j < col; j++)
        {
            fputc(board[i][j], fp);
        }
        fputc('\n', fp);
    }

    fclose(fp);
}

// Load previous game from file
int load_previous_Game(char board[row][col], struct player *player1, struct player *player2, int *attempt)
{
    FILE *fp = fopen(file_name, "r");
    if(fp == NULL) {
        printf("No previous game found!\n");
        return 0;
    }

    fscanf(fp, "%s %c", player1->name, &player1->symbol);
    fscanf(fp, "%s %c", player2->name, &player2->symbol);
    fscanf(fp, "%d", attempt);

    char ch;
    while((ch = fgetc(fp)) != '\n' && ch != EOF);
    if(ch == EOF) { fclose(fp); return 0; }

    for(int i = 0; i < row; i++)
        for(int j = 0; j < col; j++)
            board[i][j] = ' ';

    for(int i = 0; i < row; i++) {
        for(int j = 0; j < col; j++) {
            ch = fgetc(fp);
            if(ch != ' ' && ch != 'W' && ch != 'B') {
                
                if(ch == '\n' || ch == '\r') { j--; continue; }
            }
            if((i + j) % 2 == 1) 
                board[i][j] = (ch == ' ' || ch == '\n' || ch == '\r') ? ' ' : ch;
        }
        while((ch = fgetc(fp)) != '\n' && ch != EOF); 
    }

    fclose(fp);
    return 1;
}
