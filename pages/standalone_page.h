#ifndef STANDALONE_PAGE_H
#define STANDALONE_PAGE_H

#include <gui/view.h>

typedef struct StandalonePage StandalonePage;

StandalonePage* standalone_page_create(void);
void standalone_page_free(StandalonePage* page);
void standalone_page_start(StandalonePage* page);
void standalone_page_stop(StandalonePage* page);
void standalone_page_stop_worker(StandalonePage* page);
void standalone_page_tick(StandalonePage* page);
View* standalone_page_get_view(StandalonePage* page);

#endif
