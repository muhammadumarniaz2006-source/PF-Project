#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<ctype.h>

#define row 8
#define col 8
#define filename "checkers.exe"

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
//Function prototype
void initializeBoard(char board[row][col]);
void printBoard(char board[row][col]);
int ValidMove(char board[row][col], struct move moves, char playerSymbol);
void Move(char board[row][col],struct move moves);
int checkWin(char board[row][col]);
void saveGame(char board[row][col], struct player player1, struct player player2, int attempt);
int loadGame(char board[row][col], struct player *player1, struct player *player2, int *attempt);

int main()
{
  char board[row][col];
  struct player player1,player2;
  struct move moves;
  int choice, attempt=1;

  printf("=========Welcome to Console based Checkers game=========");
  printf("Enter the choice:\n1.New game\n2.Resume game\n3.Exit");
  scanf("%d",&choice);

  if(choice==2 && loadGame(board,&player1,&player2,&attempt))
  {
    printf("Game loaded succesfully");
  }
  else
  {
    printf("Enter the Name of First Player: \n");
    scanf("%s", player1.name);
    player1.symbol='W';
    printf("Enter the Name of Second Player: \n");
    scanf("%s", player2.name);
    player2.symbol='B';
    initializeBoard(board);
  }

  while(1)
  {
    printBoard(board);
    struct player current;
    current=(attempt % 2 == 1) ? player1:player2;
    printf("\n%s's turn (%c) syembol",current.name,current.symbol);
    printf("Enter the move of (currentRow,currentCol)\ntp move from (desiredRow, desiredCol)");
    scanf("%d %d %d %d", &moves.currentRow, &moves.currentCol, &moves.desiredRow, &moves.desiredCol);

    if(ValidMove(board, moves, current.symbol))
    {
      Move(board, moves);

      if(checkWin(board))
      {
        printBoard(board);
        printf("\n %s Wins",current.name);
        break;
      }
      attempt++;
    }
    else 
    {
      printf("Invalid choice !");
      continue;
    }
    saveGame(board,player1,player2,attempt);
  }

  return 0;
  
}
// Defination of Functions
void initializeBoard(char board[row][col])
{
  for(int i=0; i<row; i++)
  {
    for(int j=0; j<col; j++)
    {
      board[row][col]=' ';
    }
  }

  for(int i=0; i<3; i++)
  {
    for(int j=(i + 1) % 2; j<col; j+=2)
    {
      board[i][j]='W';
    }
  }

  for(int i=row-3; i<row; i++)
  {
    for(int j=(i + 1) % 2; j<col; j+=2)
    {
      board[i][j]='B';
    }
  }
}

void printBoard(char board[row][col])
{
  printf("\n");
  for(int i=0; i<row; i++)
  {
    printf("%d",i);
  }
  printf("\n");
  for(int i=0; i<col; i++)
  {
    printf("%d",i);
    for(int j=0; j<col; j++)
    {
      printf("%c",board[i][j]);
    }
    printf("\n");
  }
}

int ValidMove(char board[row][col], struct move moves, char playerSymbol)
{
  int direction_of_row= moves.desiredRow-moves.currentRow;
  int direction_of_col=moves.desiredCol-moves.currentCol;

  if(moves.desiredRow<0 || moves.desiredRow>=row || moves.desiredCol<0 || moves.desiredCol>=col)
  {
    return 0;
  }

  if(board[moves.currentRow][moves.currentCol]!=playerSymbol)
  {
    return 0;
  }

  if(board[moves.desiredRow][moves.desiredCol]!=' ')
  {
    return 0;
  }

  if (playerSymbol == 'W' && direction_of_row != 1 && direction_of_row != 2)
  {
    return 0;
  }

  if (playerSymbol == 'B' && direction_of_row != -1 && direction_of_row != -2)
  {
    return 0;
  }

  if (direction_of_col != 1 && direction_of_col != 2)
  {
    return 0;
  }

  return 1;
}

void makeMove(char board[row][col],struct move moves) 
{
  char piece = board[moves.currentRow][moves.currentCol];
  board[moves.currentRow][moves.currentCol] = ' ';
  board[moves.desiredRow][moves.desiredCol] = piece;
}

int checkWin(char board[row][col])
{
  int count_black=0;
  int count_white=0;

  for(int i=0; i<row; i++)
  {
    for(int j=0; j<col; j++)
    {
      if(board[i][j]=='W')
      {
        count_white++;
      }

      if(board[i][j]== 'B')
      {
        count_black++;
      }
    }
  }
  if (count_black == 0 ||count_white== 0)
  {
    return 1;
  }
  return 0;
}

