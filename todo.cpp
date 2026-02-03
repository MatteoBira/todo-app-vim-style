#include <windows.h>
#include <commctrl.h>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <commdlg.h>
#pragma comment(lib, "gdiplus.lib")
#include <gdiplus.h>
using namespace Gdiplus;

#pragma comment(lib, "comctl32.lib")

#define ID_INPUT      101
#define ID_ADD        102
#define ID_LIST       103
#define ID_DARKMODE   104

const char* SAVE_FILE = "tasks.txt";

HFONT  hFont;
HBRUSH hBgBrush;
HBRUSH hAccentBrush;
HBRUSH hListBgBrush;

// Background image - percorso fisso
Bitmap* pBackgroundImage = nullptr;
ULONG_PTR gdiplusToken;
const char* FIXED_BG_PATH = "bg.png";  // Percorso fisso per l'immagine

// Tema
bool isDarkMode = false;

// Key bindings state
DWORD lastDPressTime = 0;
bool isEditingNewTask = false;

struct TaskItem {
    std::string text;
    bool checked;
    bool selected;
};

std::vector<TaskItem> tasks;

struct ThemeColors {
    COLORREF bgColor;
    COLORREF listBgColor;
    COLORREF textColor;
    COLORREF checkedTextColor;
    COLORREF accentColor;
    COLORREF selectedColor;
};

ThemeColors lightTheme = {
    RGB(245, 247, 250),  // bgColor
    RGB(255, 255, 255),  // listBgColor
    RGB(30, 30, 30),     // textColor
    RGB(150, 150, 150),  // checkedTextColor
    RGB(52, 152, 219),   // accentColor
    RGB(200, 225, 255)   // selectedColor
};

ThemeColors darkTheme = {
    RGB(30, 30, 30),     // bgColor
    RGB(45, 45, 45),     // listBgColor
    RGB(220, 220, 220),  // textColor
    RGB(120, 120, 120),  // checkedTextColor
    RGB(100, 181, 246),  // accentColor
    RGB(60, 90, 120)     // selectedColor
};

ThemeColors currentTheme = lightTheme;

void LoadBackgroundImage()
{
    if (pBackgroundImage)
    {
        delete pBackgroundImage;
        pBackgroundImage = nullptr;
    }
    
    // Carica sempre dal percorso fisso
    WCHAR wpath[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, FIXED_BG_PATH, -1, wpath, MAX_PATH);
    
    pBackgroundImage = new Bitmap(wpath);
    
    // Se l'immagine non esiste, pBackgroundImage rimane nullptr
    if (pBackgroundImage && pBackgroundImage->GetLastStatus() != Ok)
    {
        delete pBackgroundImage;
        pBackgroundImage = nullptr;
    }
}

void ApplyTheme(HWND hwnd)
{
    currentTheme = isDarkMode ? darkTheme : lightTheme;
    
    DeleteObject(hBgBrush);
    DeleteObject(hAccentBrush);
    DeleteObject(hListBgBrush);
    
    hBgBrush = CreateSolidBrush(currentTheme.bgColor);
    hAccentBrush = CreateSolidBrush(currentTheme.accentColor);
    
    // Usa un pennello trasparente quando c'è un'immagine di sfondo
    if (pBackgroundImage)
        hListBgBrush = (HBRUSH)GetStockObject(NULL_BRUSH); // Pennello nullo (trasparente)
    else
        hListBgBrush = CreateSolidBrush(currentTheme.listBgColor);
    
    SetClassLongPtr(hwnd, GCLP_HBRBACKGROUND, (LONG_PTR)hBgBrush);
    
    InvalidateRect(hwnd, nullptr, TRUE);
}

void SaveTasks()
{
    std::ofstream file(SAVE_FILE);

    for (const auto& task : tasks)
    {
        file << task.checked << "|" << task.text << "\n";
    }
}

void LoadTasks()
{
    std::ifstream file(SAVE_FILE);
    std::string line;
    tasks.clear();

    while (std::getline(file, line))
    {
        if (line.size() < 3) continue;

        TaskItem task;
        task.checked = line[0] == '1';
        task.text = line.substr(2);
        task.selected = false;
        tasks.push_back(task);
    }
}

void UpdateListView(HWND list)
{
    // Per una lista custom, invalidiamo per ridisegnare
    InvalidateRect(list, nullptr, TRUE);
}

void SelectListItem(HWND list, int index)
{
    int count = (int)tasks.size();
    if (count == 0) return;
    
    // Clamp index
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    
    // Deselect all
    for (size_t i = 0; i < tasks.size(); i++)
    {
        tasks[i].selected = false;
    }
    
    // Select new item
    if (index < (int)tasks.size())
    {
        tasks[index].selected = true;
    }
    
    InvalidateRect(list, nullptr, TRUE);
}

int GetSelectedIndex(HWND list)
{
    for (size_t i = 0; i < tasks.size(); i++)
    {
        if (tasks[i].selected) return (int)i;
    }
    return -1;
}

void InsertTaskAfterSelected(HWND hwnd, HWND list)
{
    int selectedIndex = GetSelectedIndex(list);
    int insertIndex = (selectedIndex == -1) ? 0 : selectedIndex + 1;
    
    // Insert new task
    TaskItem newTask;
    newTask.text = "";
    newTask.checked = false;
    newTask.selected = true;
    
    // Deselect all first
    for (size_t i = 0; i < tasks.size(); i++)
    {
        tasks[i].selected = false;
    }
    
    tasks.insert(tasks.begin() + insertIndex, newTask);
    
    // Update list
    UpdateListView(list);
    
    // Focus the input field
    HWND input = GetDlgItem(hwnd, ID_INPUT);
    SetFocus(input);
    SetWindowText(input, "");
    
    isEditingNewTask = true;
    
    // Select the new empty item
    SelectListItem(list, insertIndex);
}

void DeleteSelectedTask(HWND list)
{
    int index = GetSelectedIndex(list);
    if (index != -1 && index < (int)tasks.size())
    {
        tasks.erase(tasks.begin() + index);
        UpdateListView(list);
        
        // Select next item or previous if at end
        if (!tasks.empty())
        {
            if (index >= (int)tasks.size()) index = (int)tasks.size() - 1;
            SelectListItem(list, index);
        }
    }
}

// Subclass procedure for input field to handle Enter key
LRESULT CALLBACK InputSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    HWND mainWnd = (HWND)dwRefData;
    
    if (msg == WM_KEYDOWN && wParam == VK_RETURN)
    {
        // Trigger the Add button
        SendMessage(mainWnd, WM_COMMAND, MAKEWPARAM(ID_ADD, BN_CLICKED), 0);
        return 0;
    }

    // Block WM_CHAR for Enter to prevent the beep
    if (msg == WM_CHAR && wParam == VK_RETURN)
    {
        return 0; // Consume the message silently
    }
    
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// Subclass procedure for custom ListView drawing
LRESULT CALLBACK ListViewSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    HWND mainWnd = (HWND)dwRefData;
    
    if (msg == WM_KEYDOWN || msg == WM_CHAR)
    {
        // Forward to main window
        SendMessage(mainWnd, msg, wParam, lParam);
        return 0;
    }
    else if (msg == WM_ERASEBKGND)
    {
        if (pBackgroundImage)
        {
            // Disegna l'immagine di sfondo
            HDC hdc = (HDC)wParam;
            Graphics graphics(hdc);
            
            RECT rect;
            GetClientRect(hwnd, &rect);
            
            // Cast esplicito a INT per risolvere l'ambiguità
            graphics.DrawImage(pBackgroundImage, 
                              (INT)rect.left, (INT)rect.top, 
                              (INT)(rect.right - rect.left), 
                              (INT)(rect.bottom - rect.top));
            
            return 1; // Background erased
        }
    }
    else if (msg == WM_PAINT)
    {
        // Custom painting
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        
        if (pBackgroundImage)
        {
            // Prima disegna l'immagine di sfondo
            Graphics graphics(hdc);
            RECT rect;
            GetClientRect(hwnd, &rect);
            // Cast esplicito a INT per risolvere l'ambiguità
            graphics.DrawImage(pBackgroundImage, 
                              (INT)rect.left, (INT)rect.top, 
                              (INT)(rect.right - rect.left), 
                              (INT)(rect.bottom - rect.top));
        }
        else
        {
            // Sfondo solido
            RECT rect;
            GetClientRect(hwnd, &rect);
            FillRect(hdc, &rect, hBgBrush);
        }
        
        // Ora disegna gli elementi
        RECT clientRect;
        GetClientRect(hwnd, &clientRect);
        
        // Calcola altezza riga
        int itemHeight = 30;
        
        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
        
        for (int i = 0; i < (int)tasks.size(); i++)
        {
            RECT itemRect = {0, i * itemHeight, clientRect.right, (i + 1) * itemHeight};
            
            // Controlla se l'item è visibile
            if (itemRect.top > clientRect.bottom) break;
            if (itemRect.bottom < 0) continue;
            
            // Disegna sfondo dell'item
            if (tasks[i].selected)
            {
                // Sfondo per item selezionato (semi-trasparente)
                if (pBackgroundImage)
                {
                    // Usa un pennello semi-trasparente
                    HBRUSH hSelBrush = CreateSolidBrush(currentTheme.selectedColor);
                    FillRect(hdc, &itemRect, hSelBrush);
                    DeleteObject(hSelBrush);
                }
                else
                {
                    FillRect(hdc, &itemRect, hAccentBrush);
                }
                SetTextColor(hdc, RGB(255, 255, 255));
            }
            else
            {
                // Item non selezionato - trasparente
                SetTextColor(hdc, tasks[i].checked ? 
                    currentTheme.checkedTextColor : 
                    currentTheme.textColor);
            }
            
            SetBkMode(hdc, TRANSPARENT);
            
            // Disegna checkbox
            RECT checkRect = {5, itemRect.top + 5, 20, itemRect.bottom - 5};
            DrawFrameControl(hdc, &checkRect, DFC_BUTTON, 
                           tasks[i].checked ? DFCS_BUTTONCHECK | DFCS_CHECKED : DFCS_BUTTONCHECK);
            
            // Disegna testo
            RECT textRect = itemRect;
            textRect.left = 30;
            textRect.top += 5;
            
            DrawText(hdc, tasks[i].text.c_str(), -1, &textRect, 
                    DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        }
        
        SelectObject(hdc, hOldFont);
        EndPaint(hwnd, &ps);
        return 0;
    }
    else if (msg == WM_LBUTTONDOWN)
    {
        // Gestisce click per selezionare/checkbox
        int x = LOWORD(lParam);
        int y = HIWORD(lParam);
        
        int itemHeight = 30;
        int clickedIndex = y / itemHeight;
        
        if (clickedIndex >= 0 && clickedIndex < (int)tasks.size())
        {
            // Controlla se click su checkbox
            if (x >= 5 && x <= 20)
            {
                tasks[clickedIndex].checked = !tasks[clickedIndex].checked;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            else
            {
                // Seleziona l'item
                SelectListItem(hwnd, clickedIndex);
            }
        }
        
        return 0;
    }
    else if (msg == WM_MOUSEWHEEL)
    {
        // Gestisce scroll (semplificato)
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }
    
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    static HWND hList = nullptr;
    
    switch (msg)
    {
    case WM_CREATE:
        hList = nullptr;
        break;
        
    case WM_ERASEBKGND:
    {
        if (pBackgroundImage)
        {
            HDC hdc = (HDC)wParam;
            Graphics graphics(hdc);
            
            RECT rect;
            GetClientRect(hwnd, &rect);
            
            // Cast esplicito a INT
            graphics.DrawImage(pBackgroundImage, 
                              (INT)rect.left, (INT)rect.top, 
                              (INT)rect.right, (INT)rect.bottom);
            return 1;
        }
        break;
    }
    
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        
        if (pBackgroundImage)
        {
            Graphics graphics(hdc);
            RECT rect;
            GetClientRect(hwnd, &rect);
            // Cast esplicito a INT
            graphics.DrawImage(pBackgroundImage, 
                              (INT)rect.left, (INT)rect.top, 
                              (INT)rect.right, (INT)rect.bottom);
        }
        
        EndPaint(hwnd, &ps);
        return 0;
    }
    
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
        
        if (pBackgroundImage)
        {
            // Imposta sfondo trasparente per l'input
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, currentTheme.textColor);
            
            // Per trasparenza completa usa NULL_BRUSH
            return (LRESULT)GetStockObject(NULL_BRUSH);
        }
        else
        {
            SetTextColor(hdc, currentTheme.textColor);
            SetBkColor(hdc, currentTheme.bgColor);
            return (LRESULT)hBgBrush;
        }
    }
    
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    {
        if (pBackgroundImage)
        {
            HDC hdc = (HDC)wParam;
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, currentTheme.textColor);
            return (LRESULT)GetStockObject(NULL_BRUSH);
        }
        break;
    }
    
    case WM_SIZE:
    {
        int width = LOWORD(lParam);
        int height = HIWORD(lParam);
        
        // Margini
        int margin = 20;
        int inputHeight = 30;
        int spacing = 10;
        
        // Input field - occupa tutta la larghezza meno i margini
        int inputWidth = width - 2 * margin;
        
        HWND input = GetDlgItem(hwnd, ID_INPUT);
        HWND list = GetDlgItem(hwnd, ID_LIST);
        
        // Calcola altezza disponibile per la lista
        int listTop = margin + inputHeight + spacing;
        int listHeight = height - listTop - margin - 40; // 40 per title bar
        
        if (listHeight < 100) listHeight = 100; // Minimo
        
        // Riposiziona i controlli
        if (input)
            MoveWindow(input, margin, margin, inputWidth, inputHeight, TRUE);
        
        if (list)
        {
            MoveWindow(list, margin, listTop, width - 2 * margin, listHeight, TRUE);
        }
        
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }

    case WM_KEYDOWN:
    {
        HWND focused = GetFocus();
        HWND input = GetDlgItem(hwnd, ID_INPUT);
        HWND list = GetDlgItem(hwnd, ID_LIST);
        
        // Only process keybindings if not editing input
        if (focused != input)
        {
            int vkCode = (int)wParam;
            
            // VK_J (74) or j key - muove giù
            if (vkCode == 'J')
            {
                int current = GetSelectedIndex(list);
                SelectListItem(list, current + 1);
                return 0;
            }
            
            // VK_K (75) or k key - muove su
            if (vkCode == 'K')
            {
                int current = GetSelectedIndex(list);
                SelectListItem(list, current - 1);
                return 0;
            }
            
            // VK_D (68) or d key - elimina task
            if (vkCode == 'D')
            {
                DWORD currentTime = GetTickCount();
                if (currentTime - lastDPressTime < 500) // 500ms window
                {
                    DeleteSelectedTask(list);
                    lastDPressTime = 0;
                }
                else
                {
                    lastDPressTime = currentTime;
                }
                return 0;
            }
            
            // VK_O (79) or o key - nuovo task sotto quello corrente
            if (vkCode == 'O')
            {
                InsertTaskAfterSelected(hwnd, list);
                return 0;
            }
            
            // VK_SPACE (32) - toggle checkbox
            if (vkCode == VK_SPACE)
            {
                int index = GetSelectedIndex(list);
                if (index != -1 && index < (int)tasks.size())
                {
                    tasks[index].checked = !tasks[index].checked;
                    InvalidateRect(list, nullptr, TRUE);
                }
                return 0;
            }
            
            // Ctrl+D per cambiare tema
            if (vkCode == 'D' && GetKeyState(VK_CONTROL) & 0x8000)
            {
                isDarkMode = !isDarkMode;
                ApplyTheme(hwnd);
                return 0;
            }
            
            // Ctrl+S per salvare
            if (vkCode == 'S' && GetKeyState(VK_CONTROL) & 0x8000)
            {
                SaveTasks();
                return 0;
            }
        }
        break;
    }

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_ADD)
        {
            char buffer[256];
            HWND input = GetDlgItem(hwnd, ID_INPUT);
            GetWindowText(input, buffer, 256);

            if (strlen(buffer) > 0)
            {
                HWND list = GetDlgItem(hwnd, ID_LIST);
                
                if (isEditingNewTask)
                {
                    // Update the empty task we created with 'o'
                    int index = GetSelectedIndex(list);
                    if (index != -1 && index < (int)tasks.size())
                    {
                        tasks[index].text = buffer;
                        isEditingNewTask = false;
                    }
                }
                else
                {
                    // Normal add at top
                    TaskItem newTask;
                    newTask.text = buffer;
                    newTask.checked = false;
                    newTask.selected = false;
                    
                    tasks.insert(tasks.begin(), newTask);
                }
                
                // Aggiorna la lista
                UpdateListView(list);
                
                SetWindowText(input, "");
                SetFocus(list); // Return focus to list for vim keys
            }
            else if (isEditingNewTask)
            {
                // Se l'input è vuoto e stavamo creando un task con 'o', 
                // elimina il placeholder vuoto
                HWND list = GetDlgItem(hwnd, ID_LIST);
                int index = GetSelectedIndex(list);
                if (index != -1 && index < (int)tasks.size())
                {
                    tasks.erase(tasks.begin() + index);
                    UpdateListView(list);
                }
                isEditingNewTask = false;
                SetFocus(list);
            }
        }

        break;

    case WM_DESTROY:
        SaveTasks();
        DeleteObject(hFont);
        DeleteObject(hBgBrush);
        DeleteObject(hAccentBrush);
        DeleteObject(hListBgBrush);
        if (pBackgroundImage)
            delete pBackgroundImage;
        GdiplusShutdown(gdiplusToken);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    // Initialize GDI+
    GdiplusStartupInput gdiplusStartupInput;
    GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);
    
    InitCommonControls();

    const char CLASS_NAME[] = "TodoStyledWin32";

    hBgBrush     = CreateSolidBrush(currentTheme.bgColor);
    hAccentBrush = CreateSolidBrush(currentTheme.accentColor);
    hListBgBrush = CreateSolidBrush(currentTheme.listBgColor);

    WNDCLASS wc{};
    wc.lpfnWndProc   = WindowProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = hBgBrush;
    wc.lpszClassName = CLASS_NAME;

    RegisterClass(&wc);

    HWND hwnd = CreateWindow(
        CLASS_NAME,
        "C++ To-Do App vim-style",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 
        960, 540,  // Dimensione iniziale
        nullptr, nullptr, hInstance, nullptr
    );

    // Imposta lo stile trasparente per la finestra
    SetWindowLong(hwnd, GWL_EXSTYLE, 
                  GetWindowLong(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);

    hFont = CreateFont(
        18, 0, 0, 0, FW_NORMAL,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET,
        OUT_OUTLINE_PRECIS,
        CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY,
        VARIABLE_PITCH,
        "Segoe UI"
    );

    HWND input = CreateWindow(
        "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_BORDER,
        0, 0, 0, 0,  // Temporaneo, verrà ridimensionato
        hwnd, (HMENU)ID_INPUT, hInstance, nullptr
    );

    // Creiamo una finestra semplice invece di ListView per controllare il drawing
    HWND list = CreateWindow(
        "STATIC", "",
        WS_CHILD | WS_VISIBLE | WS_BORDER,
        0, 0, 0, 0,
        hwnd, (HMENU)ID_LIST, hInstance, nullptr
    );

    // Crea un font per i controlli
    HFONT hControlFont = CreateFont(
        16, 0, 0, 0, FW_NORMAL,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET,
        OUT_OUTLINE_PRECIS,
        CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY,
        VARIABLE_PITCH,
        "Segoe UI"
    );

    SendMessage(input, WM_SETFONT, (WPARAM)hControlFont, TRUE);

    // Subclass the input to handle Enter key
    SetWindowSubclass(input, InputSubclassProc, 0, (DWORD_PTR)hwnd);
    
    // Subclass the custom list for drawing
    SetWindowSubclass(list, ListViewSubclassProc, 0, (DWORD_PTR)hwnd);

    // Carica l'immagine di sfondo dal percorso fisso
    LoadBackgroundImage();
    
    // Carica i task
    LoadTasks();
    
    // Applica il tema
    ApplyTheme(hwnd);

    // Select first item if any and give focus to list
    if (!tasks.empty())
    {
        tasks[0].selected = true;
    }
    SetFocus(list);

    // Trigger initial layout
    RECT rect;
    GetClientRect(hwnd, &rect);
    SendMessage(hwnd, WM_SIZE, 0, MAKELPARAM(rect.right, rect.bottom));

    ShowWindow(hwnd, nCmdShow);

    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    DeleteObject(hControlFont);
    return 0;
}