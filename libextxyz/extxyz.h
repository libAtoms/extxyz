/* interface for the the low-level C wrapper around libcleri parsed extxyz comment lines.

   int extxyz_read_ll(kv_grammar, fp, nat, info, arrays, comment)
   Parameters:
     cleri_grammar_t *kv_grammar: grammar, passed in so it does not have to be compiled in every time.
        calling routine should compile once and save indefinitely
     FILE *fp: file pointer to object to be read from, positioned at start of natoms line
     int *nat: storage for number of atoms
     DictEntry **info: pointer to allocated storage for info dict, will return pointer to first entry in linked list
     DictEntry **arrays: pointer to allocated storage for arrays dict, will return pointer to first entry in linked list
     char *comment: NULL or pointer to replacement comment line. Useful if a previous call failed due to parse error.
   Returns
     int 0 for failure and 1 for success.

   Usage:
      compile grammar (once)
      allocate int nat, DictEntry *info and arrays 
      pass in pointers to those 3 quantities
      test return value for error (info should have been printed to stderr if error)
      use info and arrays to construct output data structures
      call free_fict(dict) for each of them to free C-allocated memory

   DictEntry data type:
    char *key - null-terminated C string with entry key
    void *data - pointer to C-allocated data
        int: int *
        float: double *
        bool: int *
        string: char **, each element points to a malloc'ed null-terminated C string (char *)
    enum data_type data_t: indicator of stored data type
    int nrows, ncols: dimension of data.  
        nrows == ncols == 0 is a scalar
        nrows == 0, ncols > 0 is a vector
        nrows > 0, ncols > 0 is a matrix

    first_data_ll, last_data_ll, and n_in_row are for internal use only
*/

enum data_type {data_none, data_i, data_f, data_b, data_s};

// for internal use only
typedef struct data_list_struct {
    union {
        int i;
        double f;
        char *s;
        int b;
    } data;

    enum data_type data_t;

    struct data_list_struct *next;
} DataLinkedList;

typedef struct dict_entry_struct {
    char *key;

    void *data;
    enum data_type data_t; 
    int nrows, ncols;

    struct dict_entry_struct *next;

    // for internal use only
    DataLinkedList *first_data_ll, *last_data_ll;
    int n_in_row;
} DictEntry;

void print_dict(DictEntry *dict);
void free_dict(DictEntry *dict);
// Frames may be read by several threads at once, from a FILE * each, if each
// thread has a grammar of its own (compile_extxyz_kv_grammar()): a grammar
// holds the buffers its regular expressions match into. With use_cleri == 0
// no grammar is used, and extxyz_dispatch_init() has to have been called
// before the threads start.
int extxyz_read_ll(cleri_grammar_t *kv_grammar, FILE *fp, int *nat, DictEntry **info, DictEntry **arrays, char *comment, char *error_message);
int extxyz_read_ll_opts(cleri_grammar_t *kv_grammar, FILE *fp, int *nat, DictEntry **info, DictEntry **arrays, char *comment, char *error_message, int use_tokenizer, int use_cleri);
int extxyz_write_ll(FILE *fp, int nat, DictEntry *info, DictEntry *arrays);
int extxyz_write_ll_fmt(FILE *fp, int nat, DictEntry *info, DictEntry *arrays,
                        const char *fmt_i, const char *fmt_f,
                        const char *fmt_b, const char *fmt_s);
void* extxyz_malloc(size_t nbytes);

FILE *extxyz_fopen(const char *filename, const char *mode);
int extxyz_fclose(FILE *fp);
long extxyz_ftell(FILE *fp);
int extxyz_fseek(FILE *fp, long offset, int whence);
// as extxyz_ftell/extxyz_fseek, for files beyond 2 GB where long is 32 bits (Windows)
long long extxyz_ftell64(FILE *fp);
int extxyz_fseek64(FILE *fp, long long offset, int whence);

/* Skip one frame without parsing it, to find where frames start (for an index
   of a trajectory, or to reach frame N without reading the frames before it).
   int extxyz_skip_frame(fp, nat, start)
   Parameters:
     FILE *fp: file pointer, positioned at the start of a natoms line (blank
        lines before it are passed over). On success it is left at the start
        of the next frame.
     int *nat: NULL, or storage for the number of atoms of the frame
     long long *start: NULL, or storage for the offset of the frame's natoms
        line, for use with extxyz_fseek64() before extxyz_read_ll()
   Returns
     1 if a whole frame was skipped (natoms line, comment line and nat atom lines)
     0 at end of file, with no further frame
    -1 if what follows is not a frame, or the frame is cut short (as the last
       frame of a file that is still being written can be)
   Only line structure is checked: the comment line and the atom lines are not
   parsed, so a frame that is skipped successfully can still fail to read.
*/
int extxyz_skip_frame(FILE *fp, int *nat, long long *start);
