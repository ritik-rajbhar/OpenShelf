# OpenShelf

**A simple C++ (Win32) Library Management System for managing books, issuing/returning books, and searching the library collection. This project demonstrates basic CRUD operations, file-based persistence, and a user-friendly GUI.**

## Features

- **Add, Delete, Issue, and Return Books**
- **Track Total Copies, Issued Copies, and Remaining Copies**
- **Search Books by Title**
- **Tabbed Interface for Viewing and Managing Books**
- **Persistent Storage using `library.dat`**

## Screenshots

![View/Search Tab](img/ViewSearch%20Tab.png)
![Manage Tab](img/Manage%20Tab.png)
![Book Added](img/BookAdded.png)

## Getting Started

### Prerequisites
- Windows Vista or later
- To build: a C++14 compiler such as MinGW g++ (6.3 or newer). No other libraries are needed.

### Running the Application
A ready-made build is in the `compiled` folder. Open a terminal in the `Project` folder, so that the app finds `library.dat`, and run:
```
..\compiled\LibraryApp.exe
```

To build it yourself:

1. Open a terminal in the `Project` folder.
2. Compile all C++ files:
	 ```
	 g++ -std=c++14 -O2 -s *.cpp -o LibraryApp.exe -static -mwindows
	 ```
3. Run the application:
	 ```
	 .\LibraryApp.exe
	 ```

### Data Persistence
- All book data is stored in `library.dat` in the folder the app is started from.
- The app loads books from this file on startup and saves changes automatically.
- The file format is the same as in the earlier Java version, so existing data files keep working.

## Project Structure

```
Project/
	Book.h               # Book model class
	BookMap.h            # Insertion-ordered map of books (Java's LinkedHashMap)
	BookTableModel.h     # Table model for displaying books
	DataStore.h/.cpp     # Handles saving/loading books to/from file
	Library.h/.cpp       # Main library logic
	LibraryApp.cpp       # Application entry point (main window and tabs)
	ManagePanel.h/.cpp   # Panel for adding, deleting, issuing, returning books
	ViewPanel.h/.cpp     # Panel for viewing/searching books
	Table.h/.cpp         # Scrollable table (Swing's JTable)
	Metal.h/.cpp         # Swing-like look: buttons, text fields, layout, message dialog
	JavaText.h/.cpp      # Integer.parseInt and String.toLowerCase equivalents
	library.dat          # Data file (auto-created)
```

## How to Use

- **View/Search Tab:**
	- See all books in the library.
	- Search by title using the search box.
	- Columns: ID, Title, Author, Total Copies, Issued Copies, Remaining Copies.
- **Manage Tab:**
	- Add a new book (ID, Title, Author, Total Copies).
	- Delete a book by ID.
	- Issue or return a book by ID.

## License
This project is for educational purposes. Feel free to use and modify it for your own learning or projects.
